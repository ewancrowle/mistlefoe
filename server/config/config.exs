import Config

config :mistlefoe, port: 4000, data_dir: "data"

if config_env() == :test do
  config :mistlefoe, port: 4099, data_dir: "_build/test_data"
  config :logger, level: :warning
end
