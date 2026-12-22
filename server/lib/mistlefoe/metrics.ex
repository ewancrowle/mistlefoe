defmodule Mistlefoe.Metrics do
  @moduledoc """
  Numbers for Prometheus, served at /metrics on a port of their own so the public
  address never exposes them. Off unless METRICS_PORT is set.

  Everything is for this machine only: add machines up in the query. Counters
  start again from zero when the machine restarts, which rate() allows for.
  """
  use Plug.Router

  @winners [:hiders, :seekers]
  @roles [:hider, :seeker]
  @phases [:lobby, :countdown, :hiding, :hunt, :results]
  # Milliseconds. A tick has 50 before the room falls behind.
  @buckets [1, 2, 5, 10, 25, 50, 100]

  @names for(w <- @winners, do: {:round, w}) ++
           for(r <- @roles, do: {:taunt, r}) ++
           for(b <- @buckets ++ [:inf], do: {:tick, b}) ++ [:tick_us]
  @index @names |> Enum.with_index(1) |> Map.new()

  plug(:match)
  plug(:dispatch)

  get "/metrics" do
    conn |> put_resp_content_type("text/plain; version=0.0.4") |> send_resp(200, render())
  end

  match(_, do: send_resp(conn, 404, "Not found"))

  # -- recording ------------------------------------------------------------

  @doc "Call once, before anything records."
  def init, do: :persistent_term.put(__MODULE__, :counters.new(length(@names), [:write_concurrency]))

  def round_won(winner), do: add({:round, winner}, 1)
  def taunted(role), do: add({:taunt, role}, 1)

  @doc "Runs a room's tick and records how long it took."
  def time_tick(fun) do
    start = System.monotonic_time(:microsecond)
    result = fun.()
    us = System.monotonic_time(:microsecond) - start
    add({:tick, Enum.find(@buckets, :inf, &(us <= &1 * 1000))}, 1)
    add(:tick_us, us)
    result
  end

  @doc "Connected players, by registering each socket's process."
  def connected, do: Registry.register(Mistlefoe.Sockets, :player, nil)

  defp add(name, n), do: :counters.add(:persistent_term.get(__MODULE__), Map.fetch!(@index, name), n)
  defp count(name), do: :counters.get(:persistent_term.get(__MODULE__), Map.fetch!(@index, name))

  # -- rendering ------------------------------------------------------------

  def render do
    rooms = Registry.select(Mistlefoe.Registry, [{{:_, :_, :"$1"}, [], [:"$1"]}])
    phases = Enum.frequencies_by(rooms, & &1[:phase])
    memory = :erlang.memory()

    IO.iodata_to_binary([
      metric("connections", :gauge, "Open player connections", [{[], Registry.count(Mistlefoe.Sockets)}]),
      metric("rooms", :gauge, "Rooms by phase", for(p <- @phases, do: {[phase: p], Map.get(phases, p, 0)})),
      metric("players", :gauge, "Players in rooms", [
        {[kind: :human], total(rooms, :humans)},
        {[kind: :bot], total(rooms, :bots)}
      ]),
      metric(
        "rounds_total",
        :counter,
        "Finished rounds by winner",
        for(w <- @winners, do: {[winner: w], count({:round, w})})
      ),
      metric(
        "taunts_total",
        :counter,
        "Taunts by people, not bots",
        for(r <- @roles, do: {[role: r], count({:taunt, r})})
      ),
      ticks(),
      metric("profiles", :gauge, "Stored player profiles", [{[], Mistlefoe.Profiles.count()}]),
      metric("cluster_nodes", :gauge, "Machines in the cluster, this one included", [{[], length(Node.list()) + 1}]),
      metric("vm_memory_bytes", :gauge, "Memory used by the Erlang VM", [
        {[kind: :processes], memory[:processes]},
        {[kind: :binary], memory[:binary]},
        {[kind: :ets], memory[:ets]},
        {[kind: :total], memory[:total]}
      ]),
      metric("vm_processes", :gauge, "Erlang processes", [{[], :erlang.system_info(:process_count)}]),
      metric("vm_run_queue", :gauge, "Processes waiting for a CPU", [{[], :erlang.statistics(:run_queue)}])
    ])
  end

  # A Prometheus histogram: each bucket includes the ones below it.
  defp ticks do
    {rows, all} =
      Enum.map_reduce(@buckets ++ [:inf], 0, fn b, sum ->
        sum = sum + count({:tick, b})
        {{"_bucket", [le: if(b == :inf, do: "+Inf", else: b / 1000)], sum}, sum}
      end)

    name = "room_tick_seconds"
    rows = rows ++ [{"_sum", [], count(:tick_us) / 1_000_000}, {"_count", [], all}]

    [
      header(name, :histogram, "Time to advance a room by one tick")
      | for({suffix, l, v} <- rows, do: line(name <> suffix, l, v))
    ]
  end

  defp metric(name, type, help, rows),
    do: [header(name, type, help) | for({labels, v} <- rows, do: line(name, labels, v))]

  defp header(name, type, help), do: "# HELP mistlefoe_#{name} #{help}\n# TYPE mistlefoe_#{name} #{type}\n"
  defp line(name, [], v), do: "mistlefoe_#{name} #{v}\n"

  defp line(name, labels, v),
    do: "mistlefoe_#{name}{#{Enum.map_join(labels, ",", fn {k, l} -> ~s(#{k}="#{l}") end)}} #{v}\n"

  # A room that is still starting has no numbers yet.
  defp total(rooms, key), do: rooms |> Enum.map(&Map.get(&1, key, 0)) |> Enum.sum()
end
