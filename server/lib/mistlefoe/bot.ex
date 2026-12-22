defmodule Mistlefoe.Bot do
  @moduledoc """
  Stand-in players. They act through the same Room functions as people do and
  only use what a person could notice: noises, movement and what is in view.
  """
  alias Mistlefoe.{Data, Room, World}

  def new, do: %{path: [], wait: 0, lead: nil, act_at: 0, fear: 0, last: now(), settled: false, suspect: nil}

  @doc "A taunt was heard; go and have a look."
  def heard(bot, {x, z}, _now) do
    blur = fn v -> v + (:rand.uniform() - 0.5) * 3 end
    %{bot | lead: {blur.(x), blur.(z)}, path: []}
  end

  def startled(bot, now), do: %{bot | fear: now + 2500, settled: false, path: []}

  def think(room, id, now) do
    p = room.players[id]
    dt = min(now - p.bot.last, 200) / 1000
    room = put(room, id, %{p.bot | last: now})

    case {room.phase, p.role} do
      {:hiding, :hider} -> hide(room, id, now, dt)
      {:hunt, :hider} -> lurk(room, id, now, dt)
      {:hunt, :seeker} -> seek(room, id, now, dt)
      {:hiding, _} -> room
      _ -> stroll(room, id, now, dt)
    end
  end

  # -- lobby ------------------------------------------------------------------

  defp stroll(room, id, now, dt) do
    b = room.players[id].bot

    cond do
      b.path != [] ->
        walk(room, id, now, dt, 0.55)

      b.wait > now ->
        room

      :rand.uniform() < 0.06 ->
        room |> Room.taunt(id, Enum.random(0..5), now) |> put(id, %{b | wait: now + 2000})

      true ->
        a = :rand.uniform() * 6.283
        r = 3.5 + :rand.uniform() * 7
        go(room, id, {:math.cos(a) * r, :math.sin(a) * r}, now, 1500 + :rand.uniform(4000))
    end
  end

  # -- hiding -----------------------------------------------------------------

  defp hide(room, id, now, dt) do
    p = room.players[id]
    b = p.bot

    cond do
      b.path != [] ->
        walk(room, id, now, dt, 1.0)

      b.settled ->
        room

      p.prop >= 0 ->
        put(room, id, %{b | settled: true})

      b.lead == nil ->
        i = :rand.uniform(Data.placed_count()) - 1
        [_, x, z, _] = Data.placed(i)
        a = :rand.uniform() * 6.283
        room |> put(id, %{b | lead: {:prop, i}}) |> go(id, {x + :math.cos(a) * 1.3, z + :math.sin(a) * 1.3}, now, 0)

      true ->
        {:prop, i} = b.lead
        before = room
        room = Room.morph(room, id, i, now)
        q = room.players[id]
        # Out of reach means the spot was walled off, so pick another one.
        lead = if room == before, do: nil, else: b.lead
        room |> put(id, %{q.bot | lead: lead}) |> Room.update(id, &%{&1 | yaw: Enum.random(0..7) * 0.785})
    end
  end

  defp lurk(room, id, now, dt) do
    p = room.players[id]
    b = p.bot
    {gap, seeker} = nearest(room, p, :seeker)

    cond do
      b.path != [] ->
        walk(room, id, now, dt, 1.0)

      b.fear > now and seeker != nil ->
        room = if gap < 6, do: Room.tool(room, id, 1, now), else: room
        room = Room.tool(room, id, 3, now)
        go(room, id, flee_point(p, seeker), now, 0)

      not b.settled ->
        hide(room, id, now, dt)

      b.act_at == 0 ->
        put(room, id, %{b | act_at: now + 6000 + :rand.uniform(18_000)})

      b.act_at <= now and gap > 7 ->
        room =
          if :rand.uniform() < 0.25, do: Room.tool(room, id, 2, now), else: Room.taunt(room, id, Enum.random(0..4), now)

        put(room, id, %{room.players[id].bot | act_at: now + 14_000 + :rand.uniform(22_000)})

      true ->
        room
    end
  end

  defp flee_point(p, s) do
    1..12
    |> Enum.map(fn _ -> World.random_point() end)
    |> Enum.max_by(fn {x, z} -> dist(x, z, s.x, s.z) - 0.8 * dist(x, z, p.x, p.z) end)
  end

  # -- seeking ----------------------------------------------------------------

  defp seek(room, id, now, dt) do
    p = room.players[id]
    b = p.bot

    if p.chilled > now or p.stunned > now do
      room
    else
      room = if b.act_at <= now, do: room |> Room.tool(id, Enum.random(1..3), now) |> later(id, now), else: room
      p = room.players[id]
      b = notice(room, p, now)
      room = put(room, id, b)

      case b.suspect && spot(room, b.suspect) do
        {x, y, z} when x != nil ->
          if dist(x, z, p.x, p.z) < 11 and World.line_of_sight?({p.x, p.z}, {x, z}),
            do: shoot(room, id, {x, y, z}, now),
            else: chase(room, id, {x, z}, now, dt)

        _ ->
          patrol(put(room, id, %{b | suspect: nil}), id, now, dt)
      end
    end
  end

  defp later(room, id, now), do: put(room, id, %{room.players[id].bot | act_at: now + 9000 + :rand.uniform(9000)})

  # Moving things in view give themselves away; still ones rarely do.
  defp notice(room, p, now) do
    b = p.bot
    expired = b.suspect && b.wait < now
    b = if expired, do: %{b | suspect: nil}, else: b

    if b.suspect do
      b
    else
      seen =
        Enum.find(Room.hiders(room), fn h ->
          d = dist(h.x, h.z, p.x, p.z)
          moving = now - h.moved_at < 200 and h.bot != nil and h.bot.path != []
          moving = moving or (h.bot == nil and h.budget < 1.6)

          chance =
            cond do
              h.prop < 0 -> 0.5
              moving -> 0.12
              d < 4 -> 0.006
              true -> 0.0006
            end

          d < 11 and :rand.uniform() < chance and World.line_of_sight?({p.x, p.z}, {h.x, h.z})
        end)

      cond do
        seen -> %{b | suspect: {:player, seen.id}, wait: now + 5000}
        # Honest mistakes: now and then a real barrel looks shifty.
        :rand.uniform() < 0.004 -> %{b | suspect: decoy_or_prop(room, p), wait: now + 900}
        true -> b
      end
    end
  end

  defp decoy_or_prop(room, p) do
    case Enum.find(room.decoys, fn {_, d} -> dist(d.x, d.z, p.x, p.z) < 10 end) do
      {_, d} ->
        {:at, {d.x, d.y + 0.3, d.z}}

      nil ->
        near = Enum.filter(Data.village()["props"], fn [_, x, z, _] -> dist(x, z, p.x, p.z) < 5 end)
        if near != [], do: (fn [_, x, z, _] -> {:at, {x, 0.3, z}} end).(Enum.random(near))
    end
  end

  defp spot(room, {:player, id}) do
    case room.players[id] do
      %{role: :hider} = h -> {h.x, h.y + 0.25, h.z}
      _ -> nil
    end
  end

  defp spot(_, {:at, xyz}), do: xyz

  defp shoot(room, id, {x, y, z}, now) do
    p = room.players[id]

    if p.fire_at + 260 > now do
      room
    else
      wobble = fn v -> v + (:rand.uniform() - 0.5) * 0.7 end

      room
      |> Room.update(id, &%{&1 | yaw: :math.atan2(x - p.x, z - p.z)})
      |> Room.fire(id, {wobble.(x), y, wobble.(z)}, now)
    end
  end

  defp chase(room, id, target, now, dt) do
    if room.players[id].bot.path == [], do: go(room, id, target, now, nil), else: walk(room, id, now, dt, 0.95)
  end

  defp patrol(room, id, now, dt) do
    b = room.players[id].bot

    cond do
      b.path != [] -> walk(room, id, now, dt, 0.8)
      is_tuple(b.lead) and is_number(elem(b.lead, 0)) -> room |> put(id, %{b | lead: nil}) |> go(id, b.lead, now, 0)
      b.wait > now -> room
      true -> go(room, id, World.random_point(), now, 700)
    end
  end

  # -- legs -------------------------------------------------------------------

  defp go(room, id, to, now, pause) do
    p = room.players[id]
    path = World.path({p.x, p.z}, to)
    put(room, id, %{p.bot | path: path, wait: if(pause, do: now + pause, else: p.bot.wait)})
  end

  defp walk(room, id, now, dt, pace) do
    p = room.players[id]
    [{tx, tz} | rest] = p.bot.path
    d = dist(tx, tz, p.x, p.z)
    step = Room.speed(p, room, now) * pace * dt

    cond do
      d < 0.05 or (step >= d and rest != []) ->
        put(room, id, %{p.bot | path: rest})

      step <= 0 ->
        room

      true ->
        k = min(step / d, 1.0)

        room =
          Room.move(room, id, p.x + (tx - p.x) * k, 0.0, p.z + (tz - p.z) * k, :math.atan2(tx - p.x, tz - p.z), now)

        q = room.players[id]
        # Shoved off course: drop the route and think again.
        if q.x == p.x and q.z == p.z, do: put(room, id, %{q.bot | path: []}), else: room
    end
  end

  defp nearest(room, p, role) do
    room.players
    |> Map.values()
    |> Enum.filter(&(&1.role == role))
    |> Enum.map(&{dist(&1.x, &1.z, p.x, p.z), &1})
    |> Enum.min_by(&elem(&1, 0), fn -> {1.0e9, nil} end)
  end

  defp put(room, id, bot), do: Room.update(room, id, &%{&1 | bot: bot})
  defp dist(x0, z0, x1, z1), do: :math.sqrt((x0 - x1) * (x0 - x1) + (z0 - z1) * (z0 - z1))
  defp now, do: Mistlefoe.Clock.now()
end
