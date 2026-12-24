defmodule Mistlefoe.Room do
  @moduledoc """
  One village. Runs the round clock, checks everything clients claim, and
  broadcasts snapshots at 20 Hz.

      lobby -> countdown -> hiding -> hunt -> results -> lobby

  Clients simulate their own walking and send positions; the room accepts them
  only within a speed budget and outside of walls. Everything else (shots,
  morphs, tools, taunts, coins) is decided here.
  """
  use GenServer, restart: :temporary
  alias Mistlefoe.{Bot, Data, Metrics, Profiles, World}

  @game Data.game()
  @tick div(1000, @game["tick_hz"])
  @phases @game["phases"]
  @shot @game["shot"]
  @coins @game["coins"]
  @radius @game["player"]["radius"]
  @bot_names ~w(Pip Juniper Biscuit Tansy Clove Bramble Figgy Nutmeg Sorrel Wren Moss Tinsel Crumb Holly)
  @empty_after 15_000

  # -- api ------------------------------------------------------------------

  def start_link(opts),
    do: GenServer.start_link(__MODULE__, opts, name: {:via, Registry, {Mistlefoe.Registry, opts.code, %{}}})

  def join(pid, who) do
    GenServer.call(pid, {:join, who})
  catch
    :exit, _ -> {:error, "That village just closed"}
  end

  def leave(pid), do: GenServer.cast(pid, {:leave, self()})
  def cast(pid, from, msg), do: GenServer.cast(pid, {:from, from, msg})

  # -- lifecycle ------------------------------------------------------------

  @impl true
  def init(opts) do
    Process.send_after(self(), :tick, @tick)
    now = now()

    room = %{
      code: opts.code,
      name: opts.name,
      public: opts.public,
      max: opts.max,
      bots: opts.bots,
      phases: Map.merge(@phases, Map.get(opts, :phases, %{})),
      host: nil,
      players: %{},
      decoys: %{},
      next_id: 1,
      phase: :lobby,
      ends_at: nil,
      phase_at: now,
      round: 0,
      winner: nil,
      bell_at: 0,
      survive_at: 0,
      tick: 0,
      empty_since: now
    }

    {:ok, room |> fill_bots() |> publish()}
  end

  @impl true
  def handle_call({:join, who}, {pid, _}, room) do
    if count_humans(room) >= room.max do
      {:reply, {:error, "That village is full"}, room}
    else
      Process.monitor(pid)
      {room, p} = add_player(room, Map.put(who, :pid, pid))
      room = if room.host == nil, do: %{room | host: p.id}, else: room
      send_to(p, %{t: "joined", id: p.id, code: room.code, name: room.name, public: room.public, max: room.max})
      send_to(p, %{t: "fix", p: [p.x, 0, p.z], hard: true})
      room = room |> fill_bots() |> publish()
      roster(room)
      send_to(p, phase_msg(room))
      send_to(p, decoys_msg(room))
      system(room, "#{p.name} arrived")
      {:reply, :ok, room}
    end
  end

  @impl true
  def handle_cast({:leave, pid}, room), do: {:noreply, drop(room, pid)}

  def handle_cast({:from, pid, msg}, room) do
    case Enum.find(room.players, fn {_, p} -> p.pid == pid end) do
      {id, _} -> {:noreply, message(msg, id, room)}
      nil -> {:noreply, room}
    end
  end

  @impl true
  def handle_info({:DOWN, _, :process, pid, _}, room), do: {:noreply, drop(room, pid)}

  def handle_info(:tick, room) do
    Process.send_after(self(), :tick, @tick)
    now = now()
    room = %{room | tick: room.tick + 1}

    if room.empty_since && now - room.empty_since > @empty_after do
      {:stop, :normal, room}
    else
      Metrics.time_tick(fn ->
        room = room |> regen(now) |> think(now) |> tend_decoys(now) |> clock(now)
        snapshot(room, now)
        {:noreply, room}
      end)
    end
  end

  def handle_info(_, room), do: {:noreply, room}

  defp drop(room, pid) do
    case Enum.find(room.players, fn {_, p} -> p.pid == pid end) do
      nil ->
        room

      {id, p} ->
        room = %{room | players: Map.delete(room.players, id)}
        humans = humans(room)
        host = if room.host == id, do: humans |> Enum.map(& &1.id) |> Enum.min(fn -> nil end), else: room.host
        room = %{room | host: host, empty_since: if(humans == [], do: now())} |> fill_bots() |> publish()
        roster(room)
        system(room, "#{p.name} left")
        room
    end
  end

  # -- players --------------------------------------------------------------

  defp add_player(room, who) do
    id = room.next_id
    {x, z} = spawn_point(id)
    mid_round = room.phase in [:hiding, :hunt]

    p = %{
      id: id,
      pid: who[:pid],
      token: who[:token],
      name: who.name,
      color: who.color,
      ups: who.ups,
      bot: who[:bot],
      role: if(mid_round, do: :seeker, else: :none),
      first_role: if(mid_round, do: :late, else: :none),
      seeks: 0,
      x: x,
      y: 0.0,
      z: z,
      yaw: 0.0,
      prop: -1,
      hp: 100.0,
      hpmax: 100.0,
      warmth: 100.0,
      frozen: 0,
      stunned: 0,
      chilled: 0,
      boost: 0,
      cd: %{},
      fire_at: 0,
      taunt_at: 0,
      morph_at: 0,
      earned: 0,
      budget: 1.0,
      moved_at: now()
    }

    room = %{room | next_id: id + 1, players: Map.put(room.players, id, p)}
    {if(p.pid, do: %{room | empty_since: nil}, else: room), p}
  end

  defp spawn_point(id) do
    a = id * 2.399
    r = 3.9 + rem(id, 3) * 0.25
    {x, z} = {:math.cos(a) * r, :math.sin(a) * r}
    if World.blocked?(x, 0.0, z, @radius), do: spawn_point(id + 17), else: {x, z}
  end

  # Bots hold the seats that people have not taken yet.
  defp fill_bots(%{phase: phase} = room) when phase in [:hiding, :hunt], do: room

  defp fill_bots(room) do
    bots = Enum.filter(Map.values(room.players), & &1.bot)
    want = if room.bots == 0, do: 0, else: room.bots |> min(room.max - count_humans(room)) |> max(0)

    cond do
      length(bots) > want ->
        fill_bots(%{room | players: Map.delete(room.players, hd(bots).id)})

      length(bots) < want ->
        used = Enum.map(bots, & &1.name)
        ups = Map.new(Data.upgrades(), fn {id, u} -> {id, max(u["free"], Enum.random([0, 1, 1]))} end)
        who = %{name: Enum.random(@bot_names -- used), color: Enum.random(0..9), ups: ups, bot: Bot.new()}
        {room, _} = add_player(room, who)
        fill_bots(room)

      true ->
        room
    end
  end

  defp humans(room), do: Enum.filter(Map.values(room.players), & &1.pid)
  defp count_humans(room), do: length(humans(room))

  # -- messages -------------------------------------------------------------

  defp message({:rename, name, color}, id, room) do
    room = update(room, id, &%{&1 | name: name, color: color})
    roster(room)
    room
  end

  defp message({:upgrades, ups}, id, room), do: update(room, id, &%{&1 | ups: ups})

  defp message({:chat, text}, id, room) do
    p = room.players[id]
    # Mid-round chat stays inside the team, so nobody gives a hiding place away.
    team = if room.phase in [:hiding, :hunt], do: p.role
    msg = JSON.encode!(%{t: "chat", from: p.name, c: p.color, m: text, team: team != nil})
    for q <- humans(room), team == nil or q.role == team, do: push(q, msg)
    room
  end

  defp message({:game, "start", _}, id, %{phase: :lobby} = room) do
    cond do
      id != room.host -> tell(room, id, "Only the host can start")
      map_size(room.players) < 2 -> tell(room, id, "You need at least one more player")
      true -> enter(room, :countdown, now())
    end
  end

  defp message({:game, "m", %{"p" => [x, y, z, yaw]}}, id, room)
       when is_number(x) and is_number(y) and is_number(z) and is_number(yaw) and
              abs(x) < 1000 and abs(z) < 1000 and abs(yaw) < 1000 do
    move(room, id, x, y, z, yaw, now())
  end

  defp message({:game, "morph", %{"i" => i}}, id, room), do: morph(room, id, i, now())

  defp message({:game, "fire", %{"a" => [x, y, z]}}, id, room)
       when is_number(x) and is_number(y) and is_number(z) and abs(x) < 1000 and abs(y) < 1000 and abs(z) < 1000 do
    fire(room, id, {x, y, z}, now())
  end

  defp message({:game, "tool", %{"s" => slot}}, id, room) when slot in 1..3, do: tool(room, id, slot, now())
  defp message({:game, "taunt", %{"k" => k}}, id, room), do: taunt(room, id, k, now())
  defp message(_, _, room), do: room

  # -- actions (shared by people and bots) ------------------------------------

  def move(room, id, x, y, z, yaw, now) do
    p = room.players[id]
    dt = min(now - p.moved_at, 500) / 1000
    speed = speed(p, room, now)
    budget = min(p.budget + speed * 1.3 * dt, 0.35 + speed * 0.45)
    dist = :math.sqrt((x - p.x) * (x - p.x) + (z - p.z) * (z - p.z))

    ok =
      dist <= budget and y >= -0.01 and
        (dist < 0.0001 or not World.blocked?(x, y + 0.1, z, @radius * 0.8)) and
        (abs(y - p.y) < 0.001 or y <= World.support(x, z, @radius + 0.4) + 1.7)

    if ok do
      update(
        room,
        id,
        &%{&1 | x: x / 1, y: max(y, 0.0) / 1, z: z / 1, yaw: yaw / 1, budget: budget - dist, moved_at: now}
      )
    else
      send_to(p, %{t: "fix", p: [p.x, p.y, p.z]})
      update(room, id, &%{&1 | budget: budget, moved_at: now})
    end
  end

  def speed(p, room, now) do
    cond do
      p.frozen > now or p.stunned > now or p.chilled > now ->
        0.0

      room.phase == :hiding and p.role == :seeker ->
        0.0

      true ->
        base =
          case p.role do
            :hider -> @game["player"]["hider_speed"]
            :seeker -> @game["player"]["seeker_speed"]
            _ -> @game["player"]["lobby_speed"]
          end

        if p.boost > now, do: base * @game["boost"], else: base
    end
  end

  def morph(room, id, i, now) do
    p = room.players[id]
    may = p.role == :hider or room.phase in [:lobby, :countdown]

    cond do
      not may or p.morph_at > now or p.frozen > now ->
        room

      i == -1 ->
        become(room, p, -1, now)

      true ->
        case Data.placed(i) do
          [kind, x, z, _] ->
            reach = @game["morph_range"] + 0.6

            if (x - p.x) * (x - p.x) + (z - p.z) * (z - p.z) <= reach * reach,
              do: become(room, p, kind, now),
              else: room

          nil ->
            room
        end
    end
  end

  defp become(room, p, kind, now) do
    # Damage carries over as a fraction, so swapping shape never heals.
    hpmax = hpmax(p, kind)
    everyone(room, %{t: "ev", e: "morph", id: p.id, k: kind, x: p.x, y: p.y, z: p.z}, &sees?(room, &1, p))
    update(room, p.id, &%{&1 | prop: kind, hp: &1.hp / &1.hpmax * hpmax, hpmax: hpmax, morph_at: now + 500})
  end

  defp hpmax(p, kind) do
    base = if kind < 0, do: @game["player"]["hp"], else: Data.prop(kind)["hp"]
    if p.role == :hider, do: base * (1 + value(p, "varnish") / 100), else: base * 1.0
  end

  # Seekers count with closed eyes: nothing about hiders reaches them until the hunt.
  defp sees?(room, viewer, p), do: not (room.phase == :hiding and viewer.role == :seeker and p.role == :hider)

  def fire(room, id, {ax, ay, az}, now) do
    p = room.players[id]
    armed = (room.phase == :hunt and p.role == :seeker) or room.phase in [:lobby, :countdown, :results]
    busy = p.fire_at > now or p.stunned > now or p.chilled > now or p.frozen > now
    o = {p.x, p.y + 0.95, p.z}
    {dx, dy, dz} = {ax - p.x, ay - p.y - 0.95, az - p.z}
    len = :math.sqrt(dx * dx + dy * dy + dz * dz)

    if not armed or busy or len < 0.05 do
      room
    else
      d = {dx / len, dy / len, dz / len}
      {t, hit} = World.raycast(o, d, @shot["range"] / 1, targets(room, p))
      to = [p.x + elem(d, 0) * t, p.y + 0.95 + elem(d, 1) * t, p.z + elem(d, 2) * t]

      kind =
        case hit do
          {:target, {:player, _}} -> 2
          {:target, {:decoy, _}} -> 3
          {:prop, _} -> 1
          _ -> 0
        end

      everyone(room, %{t: "ev", e: "shot", id: id, a: Tuple.to_list(o), b: to, h: kind})
      cool = round(@shot["cooldown"] * 1000 / (1 + value(p, "mittens") / 100))
      room = update(room, id, &%{&1 | fire_at: now + cool})
      if room.phase == :hunt, do: land(room, id, hit, now), else: room
    end
  end

  defp targets(room, shooter) do
    players =
      for {id, q} <- room.players, id != shooter.id, room.phase != :hunt or q.role == :hider do
        {r, h} = size(q.prop)
        {q.x, q.y, q.z, r, h, {:player, id}}
      end

    decoys =
      for {id, d} <- room.decoys do
        {r, h} = size(d.prop)
        {d.x, d.y, d.z, r, h, {:decoy, id}}
      end

    players ++ decoys
  end

  defp size(-1), do: {@radius, @game["player"]["height"]}
  defp size(k), do: {Data.prop(k)["r"], Data.prop(k)["h"]}

  defp land(room, id, {:target, {:player, victim}}, now) do
    room = update(room, victim, &%{&1 | hp: &1.hp - @shot["damage"]})
    v = room.players[victim]
    if v.hp <= 0, do: caught(room, id, victim, now), else: startle(room, victim, now)
  end

  defp land(room, id, {:target, {:decoy, d}}, now) do
    gone = room.decoys[d]
    room = %{room | decoys: Map.delete(room.decoys, d)}
    everyone(room, %{t: "ev", e: "pop", x: gone.x, y: gone.y, z: gone.z})
    everyone(room, decoys_msg(room))
    chill(room, id, @shot["miss_warmth"] * 2, now)
  end

  defp land(room, id, {:prop, _}, now), do: chill(room, id, @shot["miss_warmth"], now)
  defp land(room, id, _, now), do: chill(room, id, @shot["miss_warmth"] / 3, now)

  # Each wasted snowball costs warmth. At zero the seeker has to stop and thaw.
  defp chill(room, id, amount, now) do
    p = room.players[id]
    warmth = p.warmth - amount

    if warmth <= 0 do
      everyone(room, %{t: "ev", e: "chilled", id: id})
      update(room, id, &%{&1 | warmth: 55.0, chilled: now + round(@shot["chill_time"] * 1000)})
    else
      update(room, id, &%{&1 | warmth: warmth})
    end
  end

  defp startle(room, id, now),
    do: update(room, id, fn p -> if p.bot, do: %{p | bot: Bot.startled(p.bot, now)}, else: p end)

  defp caught(room, by, id, now) do
    hunter = room.players[by]
    v = room.players[id]
    everyone(room, %{t: "ev", e: "caught", id: id, by: by, x: v.x, y: v.y, z: v.z, who: v.name, hunter: hunter.name})
    {x, z} = spawn_point(id)

    # Nobody sits out: a caught hider thaws in the plaza and joins the hunt.
    room =
      room
      |> pay(by, @coins["catch"], "Caught #{v.name}")
      |> update(id, fn p ->
        %{
          p
          | role: :seeker,
            prop: -1,
            hp: 100.0,
            hpmax: 100.0,
            warmth: 100.0,
            x: x,
            y: 0.0,
            z: z,
            cd: %{},
            frozen: 0,
            stunned: 0,
            boost: 0,
            chilled: now + 3000,
            budget: 1.0,
            bot: p.bot && Bot.new()
        }
      end)

    send_to(room.players[id], %{t: "fix", p: [x, 0, z], hard: true})
    roster(room)
    if hiders(room) == [], do: finish(room, :seekers, now), else: room
  end

  def tool(room, id, slot, now) do
    p = room.players[id]
    up = room.phase == :hunt && Data.tool(p.role, slot)
    level = up && Map.get(p.ups, up["id"], 0)

    if !up or level < 1 or Map.get(p.cd, slot, 0) > now or p.frozen > now or p.stunned > now do
      room
    else
      v = Enum.at(up["value"], level - 1)

      case use_tool(up["id"], room, p, v, now) do
        {:ok, room} ->
          ready = now + Enum.at(up["cooldown"], level - 1) * 1000
          everyone(room, %{t: "ev", e: "tool", id: id, tool: up["id"], v: v, x: p.x, y: p.y, z: p.z})
          update(room, id, &%{&1 | cd: Map.put(&1.cd, slot, ready)})

        {:no, why} ->
          tell(room, id, why)
      end
    end
  end

  defp use_tool("radar", room, p, range, _) do
    pings =
      for h <- hiders(room), near?(h, p, range) do
        a = :rand.uniform() * 2 * :math.pi()
        # Off centre, but always inside the ring that gets drawn.
        r = 1.0 + :rand.uniform() * (@game["radar_ring"] - 1.3)
        [h.x + :math.cos(a) * r, h.z + :math.sin(a) * r]
      end

    send_to(p, %{t: "ev", e: "radar", pings: pings})
    {:ok, room}
  end

  defp use_tool("freeze", room, p, secs, now) do
    hit = for h <- hiders(room), near?(h, p, @game["freeze_radius"]), do: h
    room = Enum.reduce(hit, room, fn h, r -> update(r, h.id, &%{&1 | frozen: now + round(secs * 1000)}) end)
    if hit == [], do: {:ok, room}, else: {:ok, pay(room, p.id, @coins["freeze"] * length(hit), "Froze someone nearby")}
  end

  defp use_tool("cocoa", room, p, secs, now),
    do: {:ok, update(room, p.id, &%{&1 | warmth: 100.0, chilled: 0, boost: now + round(secs * 1000)})}

  defp use_tool("stun", room, p, secs, now) do
    hit = for {_, s} <- room.players, s.role == :seeker, near?(s, p, @game["stun_radius"]), do: s
    room = Enum.reduce(hit, room, fn s, r -> update(r, s.id, &%{&1 | stunned: now + round(secs * 1000)}) end)
    if hit == [], do: {:ok, room}, else: {:ok, pay(room, p.id, @coins["stun"] * length(hit), "Snowblind hit")}
  end

  defp use_tool("decoy", _, %{prop: -1}, _, _), do: {:no, "Turn into something first"}

  defp use_tool("decoy", room, p, secs, now) do
    d = %{
      x: p.x,
      y: World.support(p.x, p.z, 0.1) |> min(p.y),
      z: p.z,
      yaw: p.yaw,
      prop: p.prop,
      until: now + secs * 1000,
      taunt_at: now + 3500
    }

    room = %{room | decoys: Map.put(room.decoys, room.next_id, d), next_id: room.next_id + 1}
    everyone(room, decoys_msg(room))
    {:ok, room}
  end

  defp use_tool("dash", room, p, secs, now), do: {:ok, update(room, p.id, &%{&1 | boost: now + round(secs * 1000)})}

  def taunt(room, id, k, now) do
    p = room.players[id]
    t = Data.taunt(k)

    if t == nil or p.taunt_at > now do
      room
    else
      if p.pid, do: Metrics.taunted(p.role)
      everyone(room, %{t: "ev", e: "taunt", k: k, id: id, x: p.x, y: p.y, z: p.z}, &sees?(room, &1, p))
      room = alert_bots(room, p, t["loud"], now)
      room = update(room, id, &%{&1 | taunt_at: now + round((t["secs"] + @game["taunt_cooldown"]) * 1000)})

      if room.phase == :hunt and p.role == :hider do
        gap = nearest_seeker(room, p)

        bonus =
          cond do
            gap < 6 -> 2.0
            gap < 12 -> 1.5
            true -> 1.0
          end

        pay(room, id, round(t["coins"] * bonus), if(bonus > 1, do: "#{t["name"]}, cheeky!", else: t["name"]))
      else
        room
      end
    end
  end

  defp alert_bots(room, %{role: :hider} = p, loud, now) do
    Enum.reduce(room.players, room, fn {id, s}, r ->
      if s.bot && s.role == :seeker && near?(s, p, loud),
        do: update(r, id, &%{&1 | bot: Bot.heard(&1.bot, {p.x, p.z}, now)}),
        else: r
    end)
  end

  defp alert_bots(room, _, _, _), do: room

  defp nearest_seeker(room, p) do
    for({_, s} <- room.players, s.role == :seeker, do: :math.sqrt((s.x - p.x) ** 2 + (s.z - p.z) ** 2))
    |> Enum.min(fn -> 1.0e9 end)
  end

  defp near?(a, b, r), do: (a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z) <= r * r
  def hiders(room), do: Enum.filter(Map.values(room.players), &(&1.role == :hider))

  defp value(p, id) do
    case Map.get(p.ups, id, 0) do
      0 -> 0
      n -> Enum.at(Data.upgrade(id)["value"], n - 1)
    end
  end

  defp pay(room, id, n, why) do
    case room.players[id] do
      nil ->
        room

      p ->
        if p.token do
          send(p.pid, {:profile, Profiles.add_coins(p.token, n)})
          send_to(p, %{t: "ev", e: "coins", n: n, why: why})
        end

        update(room, id, &%{&1 | earned: &1.earned + n})
    end
  end

  # -- clock ----------------------------------------------------------------

  defp regen(room, now) do
    heat = @shot["warmth_regen"] * @tick / 1000

    players =
      Map.new(room.players, fn {id, p} ->
        {id, if(p.chilled > now, do: p, else: %{p | warmth: min(100.0, p.warmth + heat)})}
      end)

    %{room | players: players}
  end

  defp think(room, now),
    do: Enum.reduce(room.players, room, fn {id, p}, r -> if p.bot, do: Bot.think(r, id, now), else: r end)

  defp tend_decoys(%{decoys: d} = room, _) when map_size(d) == 0, do: room

  defp tend_decoys(room, now) do
    {live, dead} = Enum.split_with(room.decoys, fn {_, d} -> d.until > now end)

    live =
      Map.new(live, fn {id, d} ->
        if d.taunt_at <= now do
          everyone(room, %{t: "ev", e: "taunt", k: Enum.random(0..4), id: 0, x: d.x, y: d.y, z: d.z})
          {id, %{d | taunt_at: now + 4500 + :rand.uniform(3500)}}
        else
          {id, d}
        end
      end)

    room = %{room | decoys: live}
    for {_, d} <- dead, do: everyone(room, %{t: "ev", e: "pop", x: d.x, y: d.y, z: d.z})
    if dead != [], do: everyone(room, decoys_msg(room))
    room
  end

  defp clock(%{phase: :lobby} = room, now) do
    # Public villages start by themselves once there is someone to play with.
    if room.public and count_humans(room) > 0 and map_size(room.players) >= 2 and now - room.phase_at > 12_000,
      do: enter(room, :countdown, now),
      else: room
  end

  defp clock(%{phase: :countdown} = room, now) do
    cond do
      map_size(room.players) < 2 -> enter(room, :lobby, now)
      now >= room.ends_at -> enter(room, :hiding, now)
      true -> room
    end
  end

  defp clock(%{phase: :hiding} = room, now) do
    cond do
      abandoned?(room) -> enter(room, :lobby, now)
      now >= room.ends_at -> enter(room, :hunt, now)
      true -> room
    end
  end

  defp clock(%{phase: :hunt} = room, now) do
    seekers = Enum.count(room.players, fn {_, p} -> p.role == :seeker end)

    cond do
      hiders(room) == [] -> finish(room, :seekers, now)
      seekers == 0 or now >= room.ends_at -> finish(room, :hiders, now)
      true -> room |> ring_bell(now) |> survivors(now)
    end
  end

  defp clock(%{phase: :results} = room, now), do: if(now >= room.ends_at, do: enter(room, :lobby, now), else: room)

  defp abandoned?(room) do
    roles = Enum.map(room.players, fn {_, p} -> p.role end)
    :hider not in roles or :seeker not in roles
  end

  defp ring_bell(%{bell_at: at} = room, now) when now < at, do: room

  defp ring_bell(room, now) do
    # The chapel bell gives every hider away for a moment.
    everyone(room, %{t: "ev", e: "bell"})

    room =
      Enum.reduce(hiders(room), room, fn h, r ->
        everyone(r, %{t: "ev", e: "taunt", k: 1, id: h.id, x: h.x, y: h.y, z: h.z, bell: true})
        alert_bots(r, h, 14, now)
      end)

    %{room | bell_at: now + round(room.phases["bell_every"] * 1000)}
  end

  defp survivors(%{survive_at: at} = room, now) when now < at, do: room

  defp survivors(room, now) do
    room = Enum.reduce(hiders(room), room, &pay(&2, &1.id, @coins["survive_tick"], ""))
    %{room | survive_at: now + @coins["survive_every"] * 1000}
  end

  defp enter(room, phase, now) do
    secs = room.phases[Atom.to_string(phase)]
    room = %{room | phase: phase, phase_at: now, ends_at: secs && now + round(secs * 1000)} |> setup(phase, now)
    room = publish(room)
    roster(room)
    everyone(room, phase_msg(room))
    room
  end

  defp setup(room, :lobby, _) do
    room = %{room | winner: nil, decoys: %{}} |> each(&reset(&1, :none)) |> fill_bots()
    everyone(room, decoys_msg(room))
    room
  end

  defp setup(room, :hiding, _) do
    ids = Map.keys(room.players)
    count = max(1, div(length(ids) + 1, 4))
    # Whoever has sought least goes first; ties are drawn from a hat.
    seekers = ids |> Enum.shuffle() |> Enum.sort_by(&room.players[&1].seeks) |> Enum.take(count)

    room =
      %{room | round: room.round + 1, decoys: %{}}
      |> each(fn p ->
        if p.id in seekers, do: %{reset(p, :seeker) | seeks: p.seeks + 1}, else: reset(p, :hider)
      end)

    room = each(room, fn p -> if p.role == :seeker, do: place(p), else: p end)
    everyone(room, decoys_msg(room))
    room
  end

  defp setup(room, :hunt, now),
    do: %{
      room
      | bell_at: now + round(room.phases["bell_every"] * 1000),
        survive_at: now + @coins["survive_every"] * 1000
    }

  defp setup(room, _, _), do: room

  defp place(p) do
    {x, z} = spawn_point(p.id)
    send_to(p, %{t: "fix", p: [x, 0, z], hard: true})
    %{p | x: x, y: 0.0, z: z, budget: 1.0}
  end

  defp reset(p, role) do
    p = %{
      p
      | role: role,
        first_role: role,
        prop: -1,
        warmth: 100.0,
        frozen: 0,
        stunned: 0,
        chilled: 0,
        boost: 0,
        cd: %{},
        fire_at: 0,
        taunt_at: 0,
        morph_at: 0,
        earned: 0,
        bot: p.bot && Bot.new()
    }

    hpmax = hpmax(p, -1)
    %{p | hp: hpmax, hpmax: hpmax}
  end

  defp finish(room, winner, now) do
    Metrics.round_won(winner)

    room =
      Enum.reduce(room.players, room, fn {id, p}, r ->
        {n, why} =
          cond do
            winner == :hiders and p.role == :hider -> {@coins["win"] + @coins["survivor"], "You stayed hidden!"}
            winner == :seekers and p.first_role == :seeker -> {@coins["win"], "The whole village found!"}
            p.first_role == :late -> {0, ""}
            true -> {@coins["round"], "For playing"}
          end

        if n > 0, do: pay(r, id, n, why), else: r
      end)

    enter(%{room | winner: winner}, :results, now)
  end

  # -- output ---------------------------------------------------------------

  defp snapshot(room, now) do
    all = Map.values(room.players)
    full = lazy_snap(room, all, false, now)
    seeker = lazy_snap(room, all, true, now)

    for p <- all, p.pid do
      push(p, if(p.role == :seeker, do: seeker, else: full))

      if rem(room.tick + p.id, 4) == 0 do
        left = fn t -> max(0, t - now) end
        cds = for s <- 1..3, do: left.(Map.get(p.cd, s, 0))

        send_to(p, %{
          t: "me",
          hp: round(p.hp),
          hpmax: round(p.hpmax),
          warm: round(p.warmth),
          cd: cds,
          taunt: left.(p.taunt_at),
          frozen: left.(p.frozen),
          stunned: left.(p.stunned),
          chilled: left.(p.chilled),
          boost: left.(p.boost),
          earned: p.earned
        })
      end
    end
  end

  defp lazy_snap(room, all, for_seekers, now) do
    rows =
      for p <- all, not (for_seekers and room.phase == :hiding and p.role == :hider) do
        # A frozen hider must not show up as such on the seekers' side.
        frozen = p.frozen > now and not for_seekers
        flags = bit(frozen, 1) + bit(p.stunned > now, 2) + bit(p.boost > now, 4) + bit(p.chilled > now, 8)
        [p.id, r2(p.x), r2(p.y), r2(p.z), r2(p.yaw), p.prop, flags]
      end

    JSON.encode!(%{t: "s", s: rows})
  end

  defp bit(true, n), do: n
  defp bit(_, _), do: 0
  defp r2(f), do: Float.round(f / 1, 3)

  defp phase_msg(room) do
    left = if room.ends_at, do: max(0, room.ends_at - now()), else: 0

    %{
      t: "phase",
      phase: room.phase,
      left: left,
      total: round((room.phases[Atom.to_string(room.phase)] || 0) * 1000),
      round: room.round,
      winner: room.winner
    }
  end

  defp decoys_msg(room),
    do: %{t: "decoys", d: for({id, d} <- room.decoys, do: [id, r2(d.x), r2(d.y), r2(d.z), r2(d.yaw), d.prop])}

  defp roster(room) do
    rows =
      for {id, p} <- room.players do
        %{
          id: id,
          name: p.name,
          c: p.color,
          role: p.role,
          first: p.first_role,
          host: id == room.host,
          bot: p.bot != nil,
          earned: p.earned
        }
      end

    everyone(room, %{t: "roster", p: rows})
  end

  defp publish(room) do
    meta = %{
      code: room.code,
      name: room.name,
      public: room.public,
      max: room.max,
      humans: count_humans(room),
      phase: room.phase,
      bots: Enum.count(room.players, fn {_, p} -> p.bot != nil end)
    }

    Registry.update_value(Mistlefoe.Registry, room.code, fn _ -> meta end)
    room
  end

  defp system(room, text), do: everyone(room, %{t: "chat", from: "", c: 0, m: text, team: false})

  defp tell(room, id, text) do
    send_to(room.players[id], %{t: "error", m: text})
    room
  end

  defp everyone(room, msg, filter \\ fn _ -> true end) do
    data = JSON.encode!(msg)
    for p <- humans(room), filter.(p), do: push(p, data)
    :ok
  end

  defp send_to(%{pid: nil}, _), do: :ok
  defp send_to(p, msg), do: push(p, JSON.encode!(msg))
  defp push(%{pid: pid}, data), do: send(pid, {:push, data})

  defp each(room, f), do: %{room | players: Map.new(room.players, fn {id, p} -> {id, f.(p)} end)}

  def update(room, id, f) do
    case room.players do
      %{^id => p} -> %{room | players: Map.put(room.players, id, f.(p))}
      _ -> room
    end
  end

  defp now, do: Mistlefoe.Clock.now()
end
