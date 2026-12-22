defmodule Mistlefoe.Rooms do
  @moduledoc """
  Creating, listing and finding rooms. A room lives on the node where it was
  created, and players on any node of the cluster can join it.
  """
  alias Mistlefoe.{Registry, Room, RoomSupervisor}

  @letters ~c"ABCDEFGHJKLMNPQRSTUVWXYZ"
  @max_rooms 500
  @timeout 1500

  def create(opts) do
    if DynamicSupervisor.count_children(RoomSupervisor).active >= @max_rooms do
      {:error, "Every village is full right now. Try again soon."}
    else
      code = free_code()
      {:ok, pid} = DynamicSupervisor.start_child(RoomSupervisor, {Room, Map.put(opts, :code, code)})
      {:ok, pid, code}
    end
  end

  def find(code) when is_binary(code) do
    code = String.upcase(code)

    case local_find(code) || Enum.find_value(others(:local_find, [code]), & &1) do
      nil -> {:error, "No village with that code"}
      pid -> {:ok, pid}
    end
  end

  def find(_), do: {:error, "No village with that code"}

  @doc "Public rooms with a free seat, lobbies first and then the fullest."
  def list_public do
    [local_list() | others(:local_list, [])]
    |> Enum.concat()
    |> Enum.sort_by(&{&1.phase != :lobby, -&1.humans})
    |> Enum.take(30)
  end

  @doc false
  def local_find(code) do
    case Elixir.Registry.lookup(Registry, code) do
      [{pid, _}] -> pid
      [] -> nil
    end
  end

  @doc false
  def local_list do
    Registry
    |> Elixir.Registry.select([{{:_, :_, :"$1"}, [], [:"$1"]}])
    |> Enum.filter(&(&1.public and &1.humans < &1.max))
  end

  # Answers from the rest of the cluster. A node that is starting or stopping
  # may not give one.
  defp others(fun, args) do
    for {:ok, answer} <- :erpc.multicall(Node.list(), __MODULE__, fun, args, @timeout), do: answer
  end

  defp free_code do
    code = for _ <- 1..4, into: "", do: <<Enum.random(@letters)>>
    if match?({:error, _}, find(code)), do: code, else: free_code()
  end
end
