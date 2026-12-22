defmodule Mistlefoe.Rooms do
  @moduledoc "Creating, listing and finding rooms."
  alias Mistlefoe.{Registry, Room, RoomSupervisor}

  @letters ~c"ABCDEFGHJKLMNPQRSTUVWXYZ"
  @max_rooms 500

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
    case Elixir.Registry.lookup(Registry, String.upcase(code)) do
      [{pid, _}] -> {:ok, pid}
      [] -> {:error, "No village with that code"}
    end
  end

  def find(_), do: {:error, "No village with that code"}

  @doc "Public rooms with a free seat, lobbies first and then the fullest."
  def list_public do
    Registry
    |> Elixir.Registry.select([{{:_, :_, :"$1"}, [], [:"$1"]}])
    |> Enum.filter(&(&1.public and &1.humans < &1.max))
    |> Enum.sort_by(&{&1.phase != :lobby, -&1.humans})
    |> Enum.take(30)
  end

  defp free_code do
    code = for _ <- 1..4, into: "", do: <<Enum.random(@letters)>>
    if Elixir.Registry.lookup(Registry, code) == [], do: code, else: free_code()
  end
end
