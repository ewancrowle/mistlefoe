defmodule Mistlefoe.Router do
  @moduledoc "Serves the web build and upgrades /ws."
  use Plug.Router

  plug(:no_cache)

  plug(Plug.Static,
    at: "/",
    from: {:mistlefoe, "priv/static"},
    gzip: true,
    only_matching: ["index", "mistlefoe", "favicon"]
  )

  plug(:match)
  plug(:dispatch)

  get "/" do
    index = Application.app_dir(:mistlefoe, "priv/static/index.html")

    cond do
      # The website is somewhere else. Keep the query, so ?room= links still work.
      site = Application.get_env(:mistlefoe, :site_url) ->
        query = if conn.query_string == "", do: "", else: "?" <> conn.query_string
        conn |> put_resp_header("location", site <> "/" <> query) |> send_resp(302, "")

      File.exists?(index) ->
        conn |> put_resp_content_type("text/html") |> send_file(200, index)

      true ->
        send_resp(conn, 503, "The client is not built yet. Run ./scripts/build_web.sh")
    end
  end

  get "/ws" do
    conn |> WebSockAdapter.upgrade(Mistlefoe.Socket, [], timeout: 45_000, max_frame_size: 4096) |> halt()
  end

  get("/health", do: send_resp(conn, 200, "ok"))
  match(_, do: send_resp(conn, 404, "Not found"))

  defp no_cache(conn, _), do: put_resp_header(conn, "cache-control", "no-cache")
end
