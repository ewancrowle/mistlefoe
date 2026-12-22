defmodule Mistlefoe.Profiles do
  @moduledoc """
  Persistent coins and upgrades, keyed by a random token each client keeps in
  local storage. There are no accounts: whoever holds the token holds the purse.

  In a cluster every node keeps a full copy on its own disk. Changes to one
  profile all go through the same node, so two of them cannot overtake each
  other, and are then copied to the rest. Nodes that meet exchange their copies
  and keep the newer version of each profile.
  """
  use GenServer
  alias Mistlefoe.Data

  @table :mistlefoe_profiles
  @batch 500

  def start_link(_), do: GenServer.start_link(__MODULE__, nil, name: __MODULE__)
  def get(token), do: call(token, {:get, token})
  def add_coins(token, n), do: call(token, {:add, token, n})
  def buy(token, id), do: call(token, {:buy, token, id})
  def rename(token, name, color), do: call(token, {:rename, token, name, color})

  def count, do: :dets.info(@table, :size)

  defp call(token, msg) do
    owner = Enum.max_by([node() | Node.list()], &:erlang.phash2({token, &1}))

    try do
      GenServer.call({__MODULE__, owner}, msg)
    catch
      # The owner just went away. Our own copy is as good as any.
      :exit, {reason, _} when owner != node() and reason != :timeout -> GenServer.call(__MODULE__, msg)
    end
  end

  @impl true
  def init(_) do
    dir = Application.fetch_env!(:mistlefoe, :data_dir)
    File.mkdir_p!(dir)
    {:ok, @table} = :dets.open_file(@table, file: String.to_charlist(Path.join(dir, "profiles.dets")), auto_save: 2000)
    :net_kernel.monitor_nodes(true)
    # Nodes that connected before this process was ready to hear about it.
    for n <- Node.list() do
      GenServer.cast({__MODULE__, n}, {:pull, node()})
      push(n)
    end

    {:ok, nil}
  end

  @impl true
  def terminate(_, _), do: :dets.close(@table)

  @impl true
  def handle_info({:nodeup, n}, s) do
    push(n)
    {:noreply, s}
  end

  def handle_info(_, s), do: {:noreply, s}

  @impl true
  def handle_cast({:pull, n}, s) do
    push(n)
    {:noreply, s}
  end

  def handle_cast({:copies, rows}, s) do
    for {token, p} <- rows, version(p) > version(stored(token)), do: :ok = :dets.insert(@table, {token, p})
    {:noreply, s}
  end

  @impl true
  def handle_call({:get, token}, _, s), do: {:reply, load(token), s}

  def handle_call({:add, token, n}, _, s) do
    p = load(token)
    {:reply, save(token, %{p | coins: p.coins + n}), s}
  end

  def handle_call({:rename, token, name, color}, _, s) do
    {:reply, save(token, %{load(token) | name: name, color: color}), s}
  end

  def handle_call({:buy, token, id}, _, s) do
    p = load(token)
    up = Data.upgrade(id)
    level = Map.get(p.ups, id, 0)

    reply =
      cond do
        up == nil ->
          {:error, "No such upgrade"}

        level >= length(up["cost"]) ->
          {:error, "Already at the top level"}

        p.coins < Enum.at(up["cost"], level) ->
          {:error, "Not enough coins"}

        true ->
          {:ok, save(token, %{p | coins: p.coins - Enum.at(up["cost"], level), ups: Map.put(p.ups, id, level + 1)})}
      end

    {:reply, reply, s}
  end

  defp load(token) do
    case stored(token) do
      nil -> %{coins: Data.game()["coins"]["start"], ups: Data.free_levels(), name: nil, color: 0}
      p -> %{p | ups: Map.merge(Data.free_levels(), p.ups)}
    end
  end

  defp save(token, p) do
    p = Map.put(p, :v, max(System.os_time(:millisecond), version(p) + 1))
    :ok = :dets.insert(@table, {token, p})
    GenServer.abcast(Node.list(), __MODULE__, {:copies, [{token, p}]})
    p
  end

  defp stored(token) do
    case :dets.lookup(@table, token) do
      [{_, p}] -> p
      [] -> nil
    end
  end

  # Profiles from before clustering have no version.
  defp version(nil), do: -1
  defp version(p), do: Map.get(p, :v, 0)

  defp push(n) do
    :dets.foldl(fn row, rows -> [row | rows] end, [], @table)
    |> Enum.chunk_every(@batch)
    |> Enum.each(&GenServer.cast({__MODULE__, n}, {:copies, &1}))
  end
end
