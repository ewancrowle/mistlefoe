# Hosting

| Part | Where | Address |
| --- | --- | --- |
| Website | Cloudflare Pages, project `mistlefoe` | https://mistlefoe.pages.dev |
| Game servers | Fly.io, app `mistlefoe`, two machines in London | `wss://mistlefoe.fly.dev/ws` |

The page connects straight to Fly. Opening the server's own address sends you to the website.

## Deploys

Every push to `main` runs CI. Once the server tests and web build pass, it deploys the servers, then the
website. **A deploy restarts the machines, which ends any rounds being played.** Coins and upgrades are kept.

| GitHub setting | What it is |
| --- | --- |
| Secret `FLY_API_TOKEN` | A Fly token that can deploy. `fly tokens create deploy -a mistlefoe`, run while logged in, makes one limited to this app |
| Secret `CLOUDFLARE_API_TOKEN` | A token that can edit Cloudflare Pages |
| Secret `CLOUDFLARE_ACCOUNT_ID` | The Cloudflare account |
| Variable `DEPLOY` | `true` to deploy. Anything else turns deploys off |

## The cluster

Machines running the same image find each other through `dns_cluster` and Fly's private DNS.

- A room lives in the memory of the machine that created it. Players on any machine can join it.
- Every machine keeps a full copy of the player profiles on its own volume, so losing one loses no coins.

```sh
fly status
fly logs
fly scale count 3          # each new machine gets its own volume
```

To add a machine in another region, use `fly scale count 1 --region iad`. Players may then be in a room
hosted far away from them, which adds delay.

## Chat

The public servers run with `CHAT = "off"` in `fly.toml`: they drop what players type, and the game hides
the chat box. The servers built into the desktop apps keep chat. Remove the line to turn it back on.
Player and village names are still typed freely.

## Metrics

Each machine serves Prometheus metrics at `/metrics` on port 9091. Fly scrapes them every 15 seconds, as
set in `fly.toml`. The port is only open on Fly's private network. Look at them in
[Fly's Grafana](https://fly-metrics.net), or run `fly proxy 9091` and open http://localhost:9091/metrics.

For a ready-made dashboard, import [`grafana/mistlefoe.json`](grafana/mistlefoe.json): in Grafana, choose
Dashboards, New, Import, upload the file, then pick the Prometheus data source at the top.

| Question | Query |
| --- | --- |
| Players connected | `sum(mistlefoe_connections{app="mistlefoe"})` |
| Rooms by phase | `sum by (phase) (mistlefoe_rooms{app="mistlefoe"})` |
| Rounds an hour, by winner | `sum by (winner) (increase(mistlefoe_rounds_total{app="mistlefoe"}[1h]))` |
| Slowest 1% of room ticks (trouble above 0.05) | `histogram_quantile(0.99, sum by (le) (rate(mistlefoe_room_tick_seconds_bucket{app="mistlefoe"}[5m])))` |
| Is the cluster whole? (should equal the machine count) | `min(mistlefoe_cluster_nodes{app="mistlefoe"})` |

Profiles are copied to every machine, so use `max(mistlefoe_profiles)`, not `sum`. To run the server with
metrics elsewhere, set `METRICS_PORT`. The full list is in `server/lib/mistlefoe/metrics.ex`.

## From scratch

```sh
fly apps create mistlefoe
echo "RELEASE_COOKIE=$(openssl rand -hex 32)" | fly secrets import --stage
fly deploy && fly scale count 2
npx wrangler pages project create mistlefoe --production-branch main
```

The Fly account needs a credit card. Without one, Fly stops every machine after five minutes.

If you use another app name or web address, change them in `fly.toml` and `.github/workflows/ci.yml`.
