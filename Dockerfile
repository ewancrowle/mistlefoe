# The game server alone; the website is on Cloudflare Pages.
FROM hexpm/elixir:1.20.5-erlang-29.2.1-debian-trixie-20261218-slim AS build
ENV MIX_ENV=prod
WORKDIR /app/server
RUN mix local.hex --force && mix local.rebar --force
COPY VERSION /app/
COPY server/mix.exs server/mix.lock ./
RUN mix deps.get --only prod && mix deps.compile
COPY shared /app/shared
COPY server/config config
COPY server/rel rel
COPY server/lib lib
RUN mix release

FROM debian:trixie-20261218-slim
RUN apt-get update && apt-get install -y --no-install-recommends libstdc++6 openssl libncurses6 ca-certificates
ENV LANG=C.UTF-8 DATA_DIR=/data
COPY --from=build /app/server/_build/prod/rel/mistlefoe /app
CMD ["/app/bin/mistlefoe", "start"]
