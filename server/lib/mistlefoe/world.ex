defmodule Mistlefoe.World do
  @moduledoc """
  Static village geometry: collision, ray casts and path finding.
  Mirrors client/src/world/village.cpp.
  """
  alias Mistlefoe.Data

  @cell 0.75
  @key {__MODULE__, :world}

  def init do
    v = Data.village()

    boxes =
      for [x, z, rot, hw, hd, top] <- v["boxes"] do
        a = rot * :math.pi() / 180
        {x, z, :math.cos(a), :math.sin(a), hw, hd, top}
      end

    scenery = for [x, z, r, top] <- v["circles"], do: {x, z, r, top, nil}

    props =
      for {[k, x, z, _], i} <- Enum.with_index(v["props"]) do
        p = Data.prop(k)
        {x, z, p["r"], p["h"], i}
      end

    world = %{
      boxes: boxes,
      circles: scenery ++ props,
      tall: Enum.filter(scenery, fn {_, _, _, t, _} -> t > 5 end),
      half: v["half"]
    }

    :persistent_term.put(@key, world)

    n = trunc(world.half / @cell)

    free =
      for i <- -n..n, j <- -n..n, not blocked?(i * @cell, 0.0, j * @cell, 0.34), into: MapSet.new(), do: {i, j}

    :persistent_term.put(@key, Map.put(world, :free, free))
    # Keep only what connects to the plaza, so bots never target a sealed pocket.
    :persistent_term.put(@key, Map.put(world, :free, flood([cell(4.0, 1.0)], MapSet.new([cell(4.0, 1.0)]))))
  end

  defp flood([], seen), do: seen

  defp flood([c | rest], seen) do
    fresh = for {n, _} <- steps(c), not MapSet.member?(seen, n), do: n
    flood(fresh ++ rest, MapSet.union(seen, MapSet.new(fresh)))
  end

  defp world, do: :persistent_term.get(@key)

  @doc "Is a body of radius r with feet at y overlapping something it cannot stand on?"
  def blocked?(x, y, z, r) do
    w = world()

    abs(x) > w.half or abs(z) > w.half or
      Enum.any?(w.boxes, fn {_, _, _, _, _, _, top} = b -> y < top - 0.06 and box_dist2(b, x, z) < r * r end) or
      Enum.any?(w.circles, fn {cx, cz, cr, top, _} ->
        y < top - 0.06 and sq(x - cx) + sq(z - cz) < sq(r + cr)
      end)
  end

  @doc "Highest surface a body could be standing on here."
  def support(x, z, r) do
    w = world()

    s =
      Enum.reduce(w.boxes, 0.0, fn {_, _, _, _, _, _, top} = b, m ->
        if top < 5 and top > m and box_dist2(b, x, z) < r * r, do: top, else: m
      end)

    Enum.reduce(w.circles, s, fn {cx, cz, cr, top, _}, m ->
      if top < 5 and top > m and sq(x - cx) + sq(z - cz) < sq(r + cr), do: top, else: m
    end)
  end

  defp box_dist2({bx, bz, c, s, hw, hd, _}, x, z) do
    dx = x - bx
    dz = z - bz
    ox = max(abs(dx * c - dz * s) - hw, 0.0)
    oz = max(abs(dx * s + dz * c) - hd, 0.0)
    ox * ox + oz * oz
  end

  @doc """
  Casts a ray against the village. `targets` is a list of
  {x, y, z, r, h, tag} upright cylinders to test as well.
  Returns {distance, hit} where hit is nil, :wall, :ground, {:prop, i} or {:target, tag}.
  """
  def raycast({ox, oy, oz}, {dx, dy, dz} = d, range, targets \\ []) do
    w = world()
    o = {ox, oy, oz}
    ground = if dy < -1.0e-6, do: -oy / dy, else: range
    best = if ground < range, do: {max(ground, 0.0), :ground}, else: {range, nil}

    best =
      Enum.reduce(w.boxes, best, fn {bx, bz, c, s, hw, hd, top}, {t, _} = acc ->
        rx = ox - bx
        rz = oz - bz
        lo = {rx * c - rz * s, oy, rx * s + rz * c}
        ld = {dx * c - dz * s, dy, dx * s + dz * c}
        closer(slab(lo, ld, hw, top, hd), t, :wall, acc)
      end)

    best =
      Enum.reduce(w.circles, best, fn {cx, cz, r, top, i}, {t, _} = acc ->
        closer(cylinder(o, d, cx, 0.0, cz, r, top), t, if(i, do: {:prop, i}, else: :wall), acc)
      end)

    Enum.reduce(targets, best, fn {cx, cy, cz, r, h, tag}, {t, _} = acc ->
      # Forgiving by a hand's width, and wins ties with the prop it hides in.
      closer(cylinder(o, d, cx, cy, cz, r + 0.12, h), t, {:target, tag}, acc)
    end)
  end

  def line_of_sight?({x0, z0}, {x1, z1}) do
    d = :math.sqrt(sq(x1 - x0) + sq(z1 - z0))

    if d < 0.01 do
      true
    else
      w = world()
      dir = {(x1 - x0) / d, 0.0, (z1 - z0) / d}
      o = {x0, 2.0, z0}

      not Enum.any?(w.boxes, fn {bx, bz, c, s, hw, hd, top} ->
        {dx, _, dz} = dir
        rx = x0 - bx
        rz = z0 - bz
        hit = slab({rx * c - rz * s, 2.0, rx * s + rz * c}, {dx * c - dz * s, 0.0, dx * s + dz * c}, hw, top, hd)
        hit != nil and hit < d
      end) and
        not Enum.any?(w.tall, fn {cx, cz, r, top, _} ->
          hit = cylinder(o, dir, cx, 0.0, cz, r, top)
          hit != nil and hit < d
        end)
    end
  end

  defp closer(nil, _, _, acc), do: acc
  defp closer(h, t, hit, _) when h < t, do: {h, hit}
  defp closer(_, _, _, acc), do: acc

  defp slab({ox, oy, oz}, {dx, dy, dz}, hw, top, hd) do
    with {a0, a1} <- axis(ox, dx, -hw, hw),
         {b0, b1} <- axis(oy, dy, 0.0, top),
         {c0, c1} <- axis(oz, dz, -hd, hd) do
      near = max(a0, max(b0, c0))
      if near <= min(a1, min(b1, c1)) and near >= 0, do: near
    end
  end

  defp axis(o, d, lo, hi) when abs(d) < 1.0e-9, do: if(o >= lo and o <= hi, do: {-1.0e9, 1.0e9})

  defp axis(o, d, lo, hi) do
    a = (lo - o) / d
    b = (hi - o) / d
    if a < b, do: {a, b}, else: {b, a}
  end

  defp cylinder({ox, oy, oz}, {dx, dy, dz}, cx, cy, cz, r, h) do
    fx = ox - cx
    fz = oz - cz
    a = dx * dx + dz * dz
    b = fx * dx + fz * dz
    c = fx * fx + fz * fz - r * r
    disc = b * b - a * c

    span =
      cond do
        a < 1.0e-9 -> if c <= 0, do: {-1.0e9, 1.0e9}
        disc < 0 -> nil
        true -> {(-b - :math.sqrt(disc)) / a, (-b + :math.sqrt(disc)) / a}
      end

    with {s0, s1} <- span, {h0, h1} <- axis(oy, dy, cy, cy + h) do
      near = max(s0, h0)
      if near <= min(s1, h1) and near >= 0, do: near
    end
  end

  # -- path finding for bots ------------------------------------------------

  def cell(x, z), do: {round(x / @cell), round(z / @cell)}
  def point({i, j}), do: {i * @cell, j * @cell}
  def free_cell?(c), do: MapSet.member?(world().free, c)

  def random_point do
    {i, j} = Enum.random(world().free)
    {i * @cell, j * @cell}
  end

  @doc "Closest open cell to a point, or nil when it is deep inside something."
  def nearest_free({i, j} = c) do
    if free_cell?(c) do
      c
    else
      candidates = for a <- -4..4, b <- -4..4, free_cell?({i + a, j + b}), do: {a * a + b * b, {i + a, j + b}}
      if candidates != [], do: candidates |> Enum.min() |> elem(1)
    end
  end

  @doc "A* over the open cells. Returns a list of {x, z}, empty when unreachable."
  def path({x0, z0}, {x1, z1}) do
    with {_, _} = from <- nearest_free(cell(x0, z0)), {_, _} = to <- nearest_free(cell(x1, z1)) do
      search(:gb_sets.singleton({0.0, from}), %{from => {0.0, nil}}, MapSet.new(), to)
    else
      _ -> []
    end
  end

  defp search(open, seen, done, to) do
    if :gb_sets.is_empty(open) do
      []
    else
      {{_, cur}, open} = :gb_sets.take_smallest(open)

      cond do
        cur == to ->
          unwind(cur, seen, [])

        MapSet.member?(done, cur) ->
          search(open, seen, done, to)

        true ->
          {g, _} = seen[cur]
          {open, seen} = Enum.reduce(steps(cur), {open, seen}, &relax(&1, &2, cur, g, to))
          search(open, seen, MapSet.put(done, cur), to)
      end
    end
  end

  defp relax({next, cost}, {open, seen}, cur, g, {ti, tj}) do
    g2 = g + cost

    case seen do
      %{^next => {old, _}} when old <= g2 ->
        {open, seen}

      _ ->
        {i, j} = next
        h = :math.sqrt((ti - i) * (ti - i) + (tj - j) * (tj - j))
        {:gb_sets.add({g2 + h, next}, open), Map.put(seen, next, {g2, cur})}
    end
  end

  defp steps({i, j}) do
    straight = for {a, b} <- [{1, 0}, {-1, 0}, {0, 1}, {0, -1}], free_cell?({i + a, j + b}), do: {{i + a, j + b}, 1.0}

    diagonal =
      for a <- [-1, 1],
          b <- [-1, 1],
          free_cell?({i + a, j + b}),
          free_cell?({i + a, j}),
          free_cell?({i, j + b}),
          do: {{i + a, j + b}, 1.4142}

    straight ++ diagonal
  end

  defp unwind(nil, _, acc), do: acc
  defp unwind(c, seen, acc), do: unwind(seen[c] |> elem(1), seen, [point(c) | acc])

  defp sq(a), do: a * a
end
