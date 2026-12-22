defmodule Mistlefoe.Application do
  @moduledoc false
  use Application
  require Logger

  @impl true
  def start(_type, _args) do
    Mistlefoe.World.init()
    port = Application.fetch_env!(:mistlefoe, :port)

    children = [
      {Registry, keys: :unique, name: Mistlefoe.Registry},
      {DynamicSupervisor, name: Mistlefoe.RoomSupervisor, strategy: :one_for_one},
      Mistlefoe.Profiles,
      {DNSCluster, query: Application.get_env(:mistlefoe, :dns_cluster_query, :ignore)},
      {Bandit, plug: Mistlefoe.Router, port: port, ip: Application.get_env(:mistlefoe, :ip, {0, 0, 0, 0})}
    ]

    # Set by the desktop app, which holds our stdin open for as long as it lives.
    if System.get_env("EXIT_WITH_PARENT"), do: spawn(&watch_parent/0)

    result = Supervisor.start_link(children, strategy: :one_for_one, name: Mistlefoe.Supervisor)
    Logger.info("Mistlefoe is open at http://localhost:#{port}")
    result
  end

  defp watch_parent do
    case IO.read(:stdio, :line) do
      line when is_binary(line) -> watch_parent()
      _closed -> System.stop()
    end
  end
end
