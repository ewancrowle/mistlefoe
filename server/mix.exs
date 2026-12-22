defmodule Mistlefoe.MixProject do
  use Mix.Project

  def project do
    [
      app: :mistlefoe,
      version: __DIR__ |> Path.join("../VERSION") |> File.read!() |> String.trim(),
      elixir: "~> 1.18",
      start_permanent: Mix.env() == :prod,
      deps: [{:bandit, "~> 1.16"}, {:websock_adapter, "~> 0.7"}, {:plug, "~> 1.16"}, {:dns_cluster, "~> 0.3"}]
    ]
  end

  def application, do: [extra_applications: [:logger], mod: {Mistlefoe.Application, []}]
end
