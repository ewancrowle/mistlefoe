defmodule Mistlefoe.Profiles do
  @moduledoc """
  Persistent coins and upgrades, keyed by a random token each client keeps in
  local storage. There are no accounts: whoever holds the token holds the purse.
  """
  use GenServer
  alias Mistlefoe.Data

  @table :mistlefoe_profiles

  def start_link(_), do: GenServer.start_link(__MODULE__, nil, name: __MODULE__)
  def get(token), do: GenServer.call(__MODULE__, {:get, token})
  def add_coins(token, n), do: GenServer.call(__MODULE__, {:add, token, n})
  def buy(token, id), do: GenServer.call(__MODULE__, {:buy, token, id})
  def rename(token, name, color), do: GenServer.call(__MODULE__, {:rename, token, name, color})

  @impl true
  def init(_) do
    dir = Application.fetch_env!(:mistlefoe, :data_dir)
    File.mkdir_p!(dir)
    {:ok, @table} = :dets.open_file(@table, file: String.to_charlist(Path.join(dir, "profiles.dets")), auto_save: 2000)
    {:ok, nil}
  end

  @impl true
  def terminate(_, _), do: :dets.close(@table)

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
    case :dets.lookup(@table, token) do
      [{_, p}] -> %{p | ups: Map.merge(Data.free_levels(), p.ups)}
      [] -> %{coins: Data.game()["coins"]["start"], ups: Data.free_levels(), name: nil, color: 0}
    end
  end

  defp save(token, p) do
    :ok = :dets.insert(@table, {token, p})
    p
  end
end
