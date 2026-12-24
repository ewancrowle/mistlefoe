defmodule MistlefoeTest do
  use ExUnit.Case
  alias Mistlefoe.{Data, Profiles, Room, Rooms, World}

  defp token, do: Base.encode16(:crypto.strong_rand_bytes(16))
  defp who(name), do: %{token: token(), name: name, color: 1, ups: Data.free_levels()}

  # A fake socket: joins from its own process and forwards everything it gets.
  defp client(room, who) do
    test = self()

    pid =
      spawn(fn ->
        send(test, {:joined, self(), Room.join(room, who)})
        loop(test)
      end)

    assert_receive {:joined, ^pid, :ok}
    pid
  end

  defp loop(test) do
    receive do
      {:push, data} -> send(test, {self(), JSON.decode!(data)})
      _ -> :ok
    end

    loop(test)
  end

  defp game(room, pid, t, m \\ %{}), do: Room.cast(room, pid, {:game, t, m})
  defp state(room), do: :sys.get_state(room)

  defp open(phases \\ %{}, bots \\ 0) do
    {:ok, pid, code} = Rooms.create(%{name: "Test", public: false, max: 8, bots: bots, phases: phases})
    {pid, code}
  end

  describe "world" do
    test "buildings block, the plaza does not, crates can be stood on" do
      assert World.blocked?(-18, 0.0, -12, 0.3)
      refute World.blocked?(4.0, 0.0, 1.0, 0.3)
      [k, x, z, _] = Enum.find(Data.village()["props"], fn [k, _, _, _] -> Data.prop(k)["id"] == "crate" end)
      h = Data.prop(k)["h"]
      assert World.blocked?(x, 0.0, z, 0.3)
      refute World.blocked?(x, h, z, 0.05)
      assert World.support(x, z, 0.3) >= h
    end

    test "shots stop at walls and find props and targets" do
      assert {_, :wall} = World.raycast({0.0, 1.0, 3.0}, {0.0, 0.0, -1.0}, 15.0)
      {t, hit} = World.raycast({4.0, 1.0, 1.0}, {0.0, 0.0, -1.0}, 15.0, [{4.0, 0.0, 0.0, 0.3, 1.4, :me}])
      assert hit == {:target, :me}
      assert t < 1.0
    end

    test "bots can walk across the village" do
      path = World.path({4.0, 1.0}, {20.0, -18.0})
      assert length(path) > 10
      for {x, z} <- path, do: refute(World.blocked?(x, 0.0, z, 0.3))
    end

    test "every prop can be reached" do
      stranded =
        for [_, x, z, _] <- Data.village()["props"], World.path({4.0, 1.0}, {x, z}) == [], do: {x, z}

      assert stranded == []
    end
  end

  test "CHAT=off drops what players type and says so on arrival" do
    on_exit(fn -> Application.delete_env(:mistlefoe, :chat) end)

    send_in = fn s, msg ->
      case Mistlefoe.Socket.handle_in({JSON.encode!(msg), [opcode: :text]}, s) do
        {:ok, s} -> {nil, s}
        {:push, {:text, reply}, s} -> {JSON.decode!(reply), s}
      end
    end

    for on <- [true, false] do
      Application.put_env(:mistlefoe, :chat, on)
      {_, code} = open()
      {:ok, s} = Mistlefoe.Socket.init([])
      {welcome, s} = send_in.(s, %{t: "hello", token: token(), name: "Ivy"})
      assert welcome["chat"] == on

      {_, s} = send_in.(s, %{t: "join", code: code})
      {_, s} = send_in.(s, %{t: "chat", m: "hello there"})
      # Waits until the room has handled everything sent so far.
      state(s.room)
      {:messages, inbox} = Process.info(self(), :messages)
      assert Enum.any?(inbox, &match?({:push, _}, &1))
      assert Enum.any?(inbox, fn m -> match?({:push, _}, m) and elem(m, 1) =~ "hello there" end) == on

      Room.leave(s.room)
      flush()
    end
  end

  test "coins buy upgrades until they run out" do
    t = token()
    assert Profiles.get(t).coins == 60
    assert {:error, "Not enough coins"} = Profiles.buy(t, "freeze")
    Profiles.add_coins(t, 100)
    assert {:ok, %{coins: 70, ups: %{"freeze" => 1}}} = Profiles.buy(t, "freeze")
    assert {:error, _} = Profiles.buy(t, "nonsense")
  end

  test "each side starts with its mild tool only" do
    ups = Profiles.get(token()).ups
    assert %{"cocoa" => 1, "dash" => 1, "radar" => 0, "stun" => 0} = ups
  end

  test "older profiles trade the free levels and keep the bought ones" do
    t = token()
    old = %{"radar" => 3, "stun" => 1, "cocoa" => 0, "dash" => 3, "freeze" => 2}
    :ok = :dets.insert(:mistlefoe_profiles, {t, %{coins: 5, ups: old, name: "Old", color: 0}})

    converted = %{"radar" => 2, "stun" => 0, "cocoa" => 1, "dash" => 3, "freeze" => 2}
    assert Map.take(Profiles.get(t).ups, Map.keys(old)) == converted
    # Saving must not convert a second time.
    Profiles.add_coins(t, 1)
    assert Map.take(Profiles.get(t).ups, Map.keys(old)) == converted
  end

  test "private rooms stay off the list, public ones appear" do
    {_, secret} = open()
    {:ok, _, code} = Rooms.create(%{name: "Open", public: true, max: 4, bots: 0})
    codes = Enum.map(Rooms.list_public(), & &1.code)
    assert code in codes
    refute secret in codes
    assert {:ok, _} = Rooms.find(String.downcase(secret))
    assert {:error, _} = Rooms.find("zzz")
  end

  test "movement is limited to walking speed and open ground" do
    {room, _} = open()
    a = client(room, who("A"))
    [{id, p}] = Map.to_list(state(room).players)
    game(room, a, "m", %{"p" => [p.x + 20, 0, p.z, 0]})
    assert_receive {^a, %{"t" => "fix"}}
    assert state(room).players[id].x == p.x
    game(room, a, "m", %{"p" => [p.x + 0.1, 0, p.z, 0]})
    assert_in_delta state(room).players[id].x, p.x + 0.1, 0.001
  end

  test "a full round: hide unseen, morph, get caught, join the hunt" do
    {room, _} = open(%{"countdown" => 0.1, "hiding" => 0.6, "hunt" => 20, "results" => 1.2})
    a = client(room, who("A"))
    b = client(room, who("B"))
    game(room, b, "start")
    assert_receive {^b, %{"t" => "error"}}
    game(room, a, "start")
    assert_receive {^a, %{"t" => "phase", "phase" => "hiding"}}, 1000

    s = state(room)
    {_, seeker} = Enum.find(s.players, fn {_, p} -> p.role == :seeker end)
    {_, hider} = Enum.find(s.players, fn {_, p} -> p.role == :hider end)

    # No hider position leaks while the seekers count.
    flush()
    spid = seeker.pid
    hpid = hider.pid
    assert_receive {^spid, %{"t" => "s", "s" => rows}}
    assert Enum.map(rows, &hd/1) == [seeker.id]

    # Put the hider next to a present by the tree and morph.
    i =
      Enum.find_index(Data.village()["props"], fn [k, x, z, _] ->
        Data.prop(k)["id"] == "gift_small" and x * x + z * z < 9
      end)

    [kind, _, _, _] = Data.placed(i)
    :sys.replace_state(room, fn r -> Room.update(r, hider.id, &%{&1 | x: 4.0, z: 0.0}) end)
    game(room, hpid, "morph", %{"i" => i})
    assert state(room).players[hider.id].prop == kind

    assert_receive {^spid, %{"t" => "phase", "phase" => "hunt"}}, 1500
    game(room, hpid, "taunt", %{"k" => 3})
    assert_receive {^hpid, %{"t" => "ev", "e" => "coins"}}

    :sys.replace_state(room, fn r -> Room.update(r, seeker.id, &%{&1 | x: 6.0, z: 0.0}) end)

    for _ <- 1..2 do
      game(room, spid, "fire", %{"a" => [4.0, 0.2, 0.0]})
      Process.sleep(450)
    end

    assert_receive {^hpid, %{"t" => "ev", "e" => "caught"}}
    assert_receive {^hpid, %{"t" => "phase", "phase" => "results", "winner" => "seekers"}}
    assert state(room).players[hider.id].role == :seeker
    assert_receive {^hpid, %{"t" => "phase", "phase" => "lobby"}}, 2500
  end

  test "wasted snowballs chill the seeker" do
    {room, _} = open(%{"countdown" => 0.05, "hiding" => 0.05, "hunt" => 20})
    a = client(room, who("A"))
    client(room, who("B"))
    game(room, a, "start")
    Process.sleep(400)
    {_, seeker} = Enum.find(state(room).players, fn {_, p} -> p.role == :seeker end)
    :sys.replace_state(room, fn r -> Room.update(r, seeker.id, &%{&1 | warmth: 2.0}) end)
    game(room, seeker.pid, "fire", %{"a" => [0.0, 1.0, 0.0]})
    assert state(room).players[seeker.id].chilled > Mistlefoe.Clock.now()
  end

  test "bots play a round among themselves without crashing" do
    {room, _} = open(%{"countdown" => 0.05, "hiding" => 16, "hunt" => 6, "bell_every" => 2, "results" => 1}, 6)
    a = client(room, who("A"))
    assert map_size(state(room).players) == 7
    game(room, a, "start")
    Process.sleep(15_000)
    bots = for {_, p} <- state(room).players, p.bot && p.role == :hider, do: p.prop
    assert Enum.count(bots, &(&1 >= 0)) >= length(bots) - 1
    Process.sleep(4000)
    assert Process.alive?(room)
  end

  test "the host seat passes on and leaving is clean" do
    {room, _} = open()
    a = client(room, who("A"))
    b = client(room, who("B"))
    host = state(room).host
    Process.exit(a, :kill)
    Process.sleep(50)
    s = state(room)
    assert map_size(s.players) == 1
    assert s.host != host
    assert s.players[s.host].pid == b
  end

  defp flush do
    receive do
      _ -> flush()
    after
      0 -> :ok
    end
  end

  describe "metrics" do
    test "counts rooms, taunts, rounds and ticks, and only answers on /metrics" do
      value = fn name ->
        conn = Mistlefoe.Metrics.call(Plug.Test.conn(:get, "/metrics"), [])
        assert conn.status == 200
        [_, v] = Regex.run(~r/^mistlefoe_#{Regex.escape(name)} (\S+)$/m, conn.resp_body)
        {n, ""} = Float.parse(v)
        n
      end

      watched = [~s(taunts_total{role="hider"}), ~s(rounds_total{winner="hiders"}), "room_tick_seconds_count"]
      before = Map.new(watched, &{&1, value.(&1)})

      {room, _} = open(%{"countdown" => 0.1, "hiding" => 0.1, "hunt" => 1, "results" => 5}, 1)
      pid = client(room, who("Meter"))
      assert value.(~s(players{kind="human"})) >= 1
      game(room, pid, "start")
      assert_receive {^pid, %{"t" => "phase", "phase" => "hunt"}}, 3000

      # The bot may have been picked as the hider.
      :sys.replace_state(room, fn r ->
        %{r | players: Map.new(r.players, fn {i, p} -> {i, %{p | role: if(p.pid, do: :hider, else: :seeker)}} end)}
      end)

      game(room, pid, "taunt", %{"k" => 0})
      assert_receive {^pid, %{"t" => "phase", "phase" => "results", "winner" => "hiders"}}, 4000
      # At least one more: rooms left over from other tests count here too.
      for name <- Enum.take(watched, 2), do: assert(value.(name) >= before[name] + 1)
      assert value.("room_tick_seconds_count") > before["room_tick_seconds_count"]
      assert value.(~s(room_tick_seconds_bucket{le="+Inf"})) >= value.(~s(room_tick_seconds_bucket{le="0.05"}))
      assert Mistlefoe.Metrics.call(Plug.Test.conn(:get, "/"), []).status == 404
    end
  end
end
