# Hosting

| Part | Where | Address |
| --- | --- | --- |
| Website | Cloudflare Pages, project `mistlefoe` | https://mistlefoe.crowle.me |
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

## From scratch

```sh
fly apps create mistlefoe
echo "RELEASE_COOKIE=$(openssl rand -hex 32)" | fly secrets import --stage
fly deploy && fly scale count 2
npx wrangler pages project create mistlefoe --production-branch main
```

The Fly account needs a credit card. Without one, Fly stops every machine after five minutes.

Then add `mistlefoe.crowle.me` under the Pages project's custom domains. If you use another app name or
domain, change them in `fly.toml` and `.github/workflows/ci.yml`.
