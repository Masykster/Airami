# Airami Realtime API + SvelteKit 5 PWA (single production container)
# Build from repository root:
#   docker build -f services/api/Dockerfile -t airami-api .

# --- Stage 1: Build SvelteKit static SPA + PWA -------------------------------
FROM oven/bun:1-alpine AS web-builder

WORKDIR /web

COPY apps/web/package.json apps/web/bun.lock ./
RUN bun install --frozen-lockfile

COPY apps/web ./

ARG PUBLIC_API_BASE=""
ARG PUBLIC_WS_URL=""
ENV PUBLIC_API_BASE=${PUBLIC_API_BASE} \
    PUBLIC_WS_URL=${PUBLIC_WS_URL}

RUN bun run build

# --- Stage 2: Build Rust Axum realtime binary --------------------------------
FROM rust:1-bookworm AS rust-builder

WORKDIR /src

COPY services/api/Cargo.toml services/api/Cargo.lock ./
COPY services/api/src ./src

RUN cargo build --release --locked

# --- Stage 3: Minimal runtime image ------------------------------------------
FROM debian:bookworm-slim AS runtime

RUN apt-get update \
    && apt-get install -y --no-install-recommends ca-certificates curl gosu \
    && rm -rf /var/lib/apt/lists/* \
    && groupadd --gid 1000 airami \
    && useradd --uid 1000 --gid 1000 --create-home --shell /usr/sbin/nologin airami \
    && mkdir -p /data /srv/web \
    && chown -R 1000:1000 /data

COPY --from=rust-builder /src/target/release/airami-api /usr/local/bin/airami-api
COPY --from=web-builder /web/build /srv/web
COPY services/api/entrypoint.sh /usr/local/bin/entrypoint.sh
RUN sed -i 's/\r$//' /usr/local/bin/entrypoint.sh && chmod 0755 /usr/local/bin/entrypoint.sh

ENV AIRAMI_BIND=0.0.0.0:8080 \
    AIRAMI_DB_PATH=/data/airami.db \
    AIRAMI_DATASET_PATH=/data/dataset.csv \
    AIRAMI_WEB_DIST=/srv/web \
    AIRAMI_ML_URL=http://ml:8001 \
    RUST_LOG=info,airami_api=info

EXPOSE 8080

HEALTHCHECK --interval=30s --timeout=5s --start-period=10s --retries=3 \
    CMD curl -fsS http://127.0.0.1:8080/api/health || exit 1

ENTRYPOINT ["/usr/local/bin/entrypoint.sh"]
CMD ["airami-api"]
