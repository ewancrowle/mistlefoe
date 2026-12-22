defmodule Mistlefoe.Data do
  @moduledoc """
  Balance and map data. The same two JSON files are compiled into the C++
  client, so both sides always agree on speeds, costs, props and colliders.
  """
  @shared Path.expand("../../../shared", __DIR__)
  @game_path Path.join(@shared, "game.json")
  @village_path Path.join(@shared, "village.json")
  @external_resource @game_path
  @external_resource @village_path

  @game @game_path |> File.read!() |> JSON.decode!()
  @village @village_path |> File.read!() |> JSON.decode!() |> Map.drop(["paths", "garlands", "buildings"])
  @props List.to_tuple(@game["props"])
  @placed List.to_tuple(@village["props"])
  @taunts List.to_tuple(@game["taunts"])
  @upgrades Map.new(@game["upgrades"], &{&1["id"], &1})

  def game, do: @game
  def village, do: @village

  def prop(i), do: elem(@props, i)
  def prop_count, do: tuple_size(@props)

  @doc "A prop standing in the village: [kind, x, z, rot]."
  def placed(i) when is_integer(i) and i >= 0 and i < tuple_size(@placed), do: elem(@placed, i)
  def placed(_), do: nil
  def placed_count, do: tuple_size(@placed)

  def taunt(i) when is_integer(i) and i >= 0 and i < tuple_size(@taunts), do: elem(@taunts, i)
  def taunt(_), do: nil
  def taunt_count, do: tuple_size(@taunts)

  def upgrades, do: @upgrades
  def upgrade(id), do: @upgrades[id]

  def tool(role, slot) do
    role = Atom.to_string(role)
    Enum.find_value(@upgrades, fn {_, u} -> if u["role"] == role and u["slot"] == slot, do: u end)
  end

  @doc "Upgrade levels a brand new player owns."
  def free_levels, do: Map.new(@upgrades, fn {id, u} -> {id, u["free"]} end)
end
