defmodule Mistlefoe.Clock do
  @moduledoc "Milliseconds since boot. Never negative, unlike raw monotonic time, so 0 can mean \"not set\"."
  def now,
    do: System.convert_time_unit(System.monotonic_time() - :erlang.system_info(:start_time), :native, :millisecond)
end
