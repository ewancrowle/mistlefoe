import Config

if port = System.get_env("PORT"), do: config(:mistlefoe, port: String.to_integer(port))

if bind = System.get_env("BIND") do
  {:ok, ip} = :inet.parse_address(String.to_charlist(bind))
  config :mistlefoe, ip: ip
end

if dir = System.get_env("DATA_DIR"), do: config(:mistlefoe, data_dir: dir)
