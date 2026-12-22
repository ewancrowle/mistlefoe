import Config

if port = System.get_env("PORT"), do: config(:mistlefoe, port: String.to_integer(port))
if port = System.get_env("METRICS_PORT"), do: config(:mistlefoe, metrics_port: String.to_integer(port))

if bind = System.get_env("BIND") do
  {:ok, ip} = :inet.parse_address(String.to_charlist(bind))
  config :mistlefoe, ip: ip
end

if dir = System.get_env("DATA_DIR"), do: config(:mistlefoe, data_dir: dir)
if query = System.get_env("DNS_CLUSTER_QUERY"), do: config(:mistlefoe, dns_cluster_query: query)
if System.get_env("CHAT") == "off", do: config(:mistlefoe, chat: false)
if site = System.get_env("SITE_URL"), do: config(:mistlefoe, site_url: site)
