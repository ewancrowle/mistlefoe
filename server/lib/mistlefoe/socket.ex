defmodule Mistlefoe.Socket do
  @moduledoc "One connected client. Owns the profile token; game messages go to the room."
  @behaviour WebSock
  alias Mistlefoe.{Profiles, Room, Rooms}

  # Moves arrive 20 times a second; anything far above that is a flood.
  @rate 70

  @impl true
  def init(_) do
    # Browsers answer pings even in background tabs, which keeps idle sockets open.
    Process.send_after(self(), :ping, 20_000)
    Mistlefoe.Metrics.connected()
    {:ok, %{token: nil, room: nil, ref: nil, name: "Guest", color: 0, count: 0, window: now()}}
  end

  @impl true
  def handle_in({text, opcode: :text}, s) do
    s = if now() - s.window > 1000, do: %{s | count: 0, window: now()}, else: %{s | count: s.count + 1}

    if s.count > @rate do
      {:stop, :normal, 1008, s}
    else
      case JSON.decode(text) do
        {:ok, %{"t" => t} = m} -> handle(t, m, s)
        _ -> {:ok, s}
      end
    end
  end

  def handle_in(_, s), do: {:ok, s}

  defp handle("hello", %{"token" => token} = m, s) when is_binary(token) and byte_size(token) in 16..64 do
    name = clean(m["name"], 14, "Guest")
    color = if m["color"] in 0..9, do: m["color"], else: 0
    profile = Profiles.rename(token, name, color)
    if s.room, do: Room.cast(s.room, self(), {:rename, name, color})
    welcome = Map.put(profile_msg(profile, "welcome"), :chat, chat?())
    reply(welcome, %{s | token: token, name: name, color: color})
  end

  defp handle(_, _, %{token: nil} = s), do: {:ok, s}
  defp handle("rooms", _, s), do: reply(%{t: "rooms", rooms: Enum.map(Rooms.list_public(), &room_row/1)}, s)

  defp handle("create", m, s) do
    opts = %{
      name: clean(m["name"], 22, s.name <> "'s village"),
      public: m["public"] == true,
      max: clamp(m["max"], 2, 16, 10),
      bots: clamp(m["bots"], 0, 9, 0)
    }

    with {:ok, pid, _} <- Rooms.create(opts), do: enter(pid, s), else: ({:error, why} -> oops(why, s))
  end

  defp handle("join", m, s) do
    with {:ok, pid} <- Rooms.find(m["code"]), do: enter(pid, s), else: ({:error, why} -> oops(why, s))
  end

  defp handle("quick", _, s) do
    case Enum.find(Rooms.list_public(), &(&1.phase in [:lobby, :countdown])) do
      nil -> handle("create", %{"public" => true, "bots" => 6, "max" => 10}, s)
      row -> handle("join", %{"code" => row.code}, s)
    end
  end

  defp handle("leave", _, s), do: reply(%{t: "left"}, leave(s))

  defp handle("buy", %{"id" => id}, s) do
    case Profiles.buy(s.token, id) do
      {:ok, p} ->
        if s.room, do: Room.cast(s.room, self(), {:upgrades, p.ups})
        reply(profile_msg(p, "profile"), s)

      {:error, why} ->
        oops(why, s)
    end
  end

  defp handle("chat", %{"m" => text}, %{room: room} = s) when room != nil do
    case clean(text, 80, "") do
      "" -> :ok
      msg -> if chat?(), do: Room.cast(room, self(), {:chat, msg})
    end

    {:ok, s}
  end

  defp handle(t, m, %{room: room} = s) when room != nil and t in ~w(m morph fire tool taunt start) do
    Room.cast(room, self(), {:game, t, m})
    {:ok, s}
  end

  defp handle(_, _, s), do: {:ok, s}

  # On unless the server was started with CHAT=off.
  defp chat?, do: Application.get_env(:mistlefoe, :chat, true)

  defp enter(pid, s) do
    s = leave(s)

    case Room.join(pid, %{token: s.token, name: s.name, color: s.color, ups: Profiles.get(s.token).ups}) do
      :ok -> {:ok, %{s | room: pid, ref: Process.monitor(pid)}}
      {:error, why} -> oops(why, s)
    end
  end

  defp leave(%{room: nil} = s), do: s

  defp leave(s) do
    Process.demonitor(s.ref, [:flush])
    Room.leave(s.room)
    %{s | room: nil, ref: nil}
  end

  @impl true
  def handle_info(:ping, s) do
    Process.send_after(self(), :ping, 20_000)
    {:push, {:ping, ""}, s}
  end

  def handle_info({:push, data}, s), do: {:push, {:text, data}, s}
  def handle_info({:profile, p}, s), do: reply(profile_msg(p, "profile"), s)

  def handle_info({:DOWN, ref, _, _, _}, %{ref: ref} = s) do
    {:push, [{:text, JSON.encode!(%{t: "left"})}, {:text, JSON.encode!(%{t: "error", m: "The village closed"})}],
     %{s | room: nil, ref: nil}}
  end

  def handle_info(_, s), do: {:ok, s}

  @impl true
  def terminate(_, _), do: :ok

  defp profile_msg(p, t), do: %{t: t, coins: p.coins, ups: p.ups}
  defp room_row(r), do: %{code: r.code, name: r.name, n: r.humans, max: r.max, phase: r.phase, bots: r.bots}
  defp reply(m, s), do: {:push, {:text, JSON.encode!(m)}, s}
  defp oops(why, s), do: reply(%{t: "error", m: why}, s)
  defp now, do: Mistlefoe.Clock.now()

  defp clamp(n, lo, hi, _) when is_integer(n), do: n |> max(lo) |> min(hi)
  defp clamp(_, _, _, default), do: default

  # The client font covers printable ASCII.
  defp clean(text, max, default) when is_binary(text) do
    case for(<<c <- text>>, c in 32..126, into: "", do: <<c>>) |> String.trim() |> String.slice(0, max) do
      "" -> default
      ok -> ok
    end
  end

  defp clean(_, _, default), do: default
end
