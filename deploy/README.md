# Airami Realtime Web Platform — Panduan `.env` & Deployment (Tahap 3)

Stack produksi menggabungkan **SvelteKit 5 + PWA** langsung ke dalam container **Rust Axum** (`services/api/Dockerfile`), sementara **Python ML sidecar** (`services/ml/Dockerfile`) berjalan di jaringan internal Docker dan tidak diekspos ke internet publik.

## 1. Peta File `.env` & `.env.example`

| Lokasi | Template | Dipakai Oleh |
|---|---|---|
| `.env` (root) | [`.env.example`](../.env.example) | `docker compose` (lokal & VPS + Caddy) |
| `services/api/.env` | [`services/api/.env.example`](../services/api/.env.example) | `cargo run` / `.\scripts\dev.ps1` |
| `services/ml/.env` | [`services/ml/.env.example`](../services/ml/.env.example) | `uv run uvicorn` / `.\scripts\dev.ps1` |
| `apps/web/.env` | [`apps/web/.env.example`](../apps/web/.env.example) | `bun run dev` / `bun run build` |

Semua file `.env`, `.env.*` (kecuali `.env.example`), `*.crt`, `*.pem`, dan `*.key` diabaikan di `.gitignore` root dan `.dockerignore` sehingga kredensial tidak pernah ikut ter-commit atau masuk ke image Docker.

### Nilai yang Perlu Diisi
1. **`AIRAMI_CONTROL_PASSWORD`** (wajib untuk deploy publik) — kunci area developer `/dev` beserta semua API di belakangnya (lihat [Yang terbuka dan yang terkunci](#5-catatan-keamanan--backup)):
   ```powershell
   # PowerShell
   [Convert]::ToBase64String((1..24 | ForEach-Object { Get-Random -Max 256 }))
   ```
   ```bash
   # Linux / macOS
   openssl rand -base64 24
   ```
2. **EMQX Cloud MQTT TLS** (`AIRAMI_MQTT_HOST`, `USERNAME`, `PASSWORD`, `DEVICE`) — kosongkan `AIRAMI_MQTT_HOST` bila hanya ingin mode simulator. `emqxsl-ca.crt` biasanya tidak diperlukan karena trust store sistem (`ca-certificates`) sudah memercayai CA publik; bila diperlukan, pasang volume `./emqxsl-ca.crt:/certs/emqxsl-ca.crt:ro` pada service `api` di `docker-compose.yml` dan isi `AIRAMI_MQTT_CA_FILE=/certs/emqxsl-ca.crt`.
3. **LLM Assistant** (`AIRAMI_LLM_BASE_URL`, `AIRAMI_LLM_API_KEY`, `AIRAMI_LLM_MODEL`) — opsional; mendukung endpoint OpenAI-compatible apa pun (mis. Google Gemini `gemini-2.5-flash` atau Ollama).

## 2. Uji Lokal dengan Docker Compose

Pastikan Docker Desktop berjalan, lalu dari root repo:

```powershell
docker compose up -d --build
docker compose ps
```

Buka **http://127.0.0.1:8080** — Rust melayani antarmuka SvelteKit PWA, REST API (`/api/*`), dan WebSocket (`/ws`) dari satu port. Service `ml` hanya dapat diakses di jaringan internal (`http://ml:8001`).

### Menyalin Database & Model Lama ke Volume Docker (Opsional)

Jika ingin membawa riwayat `airami.db`, `dataset.csv`, dan model terlatih (`model.joblib`, `forecast.joblib`) ke Docker volume:

```powershell
docker compose up -d --no-build
docker compose cp airami-dashboard/data/airami.db api:/data/airami.db
docker compose cp airami-dashboard/data/dataset.csv api:/data/dataset.csv
docker compose cp airami-dashboard/models/model.joblib ml:/models/model.joblib
docker compose cp airami-dashboard/models/forecast.joblib ml:/models/forecast.joblib
docker compose cp airami-dashboard/models/metrics.json ml:/models/metrics.json
docker compose cp airami-dashboard/models/forecast_metrics.json ml:/models/forecast_metrics.json
docker compose restart api ml
```

*(Pastikan kepemilikan file di dalam volume sesuai UID/GID `1000:1000` bila menyalin dari Linux root.)*

## 3. Deploy ke VPS + Caddy HTTPS (Direkomendasikan)

1. Arahkan DNS A/AAAA domain (mis. `airami.domainkamu.com`) ke IP VPS dan buka port TCP `80`, `443`, serta UDP `443`.
2. Di `.env` root pada VPS, isi:
   ```env
   AIRAMI_DOMAIN=airami.domainkamu.com
   AIRAMI_CORS_ORIGINS=https://airami.domainkamu.com
   AIRAMI_CONTROL_PASSWORD=<secret-panjang>
   AIRAMI_MQTT_HOST=<host-emqx>
   AIRAMI_MQTT_USERNAME=<user-emqx>
   AIRAMI_MQTT_PASSWORD=<pass-emqx>
   ```
3. Jalankan stack produksi beserta reverse proxy Caddy:
   ```bash
   docker compose --profile production up -d --build
   ```
4. Port `8080` hanya terikat ke `127.0.0.1` sehingga trafik publik wajib lewat HTTPS Caddy (dengan TLS otomatis Let's Encrypt, HTTP/3, zstd/gzip, dan upgrade WebSocket `/ws`).
5. Setelah HTTPS stabil, aktifkan header `Strict-Transport-Security` di `deploy/Caddyfile`.

## 4. Alternatif: Fly.io Region `sin` (Singapore)

File [`fly.toml`](../fly.toml) sudah disiapkan untuk region `sin` (terdekat ke Indonesia & EMQX `asia-southeast1`) dengan `auto_stop_machines = "off"` agar subscriber MQTT tetap tersambung 24/7:

```bash
fly launch --no-deploy --copy-config
fly volumes create airami_data --region sin --size 1
fly secrets set \
  AIRAMI_CONTROL_PASSWORD="<secret-panjang>" \
  AIRAMI_CORS_ORIGINS="https://airami-web.fly.dev" \
  AIRAMI_MQTT_HOST="<host-emqx>" \
  AIRAMI_MQTT_USERNAME="<user-emqx>" \
  AIRAMI_MQTT_PASSWORD="<pass-emqx>"
fly deploy
```

Untuk fitur forecast & training di Fly.io, deploy `services/ml/Dockerfile` sebagai aplikasi privat terpisah bernama `airami-ml` (tanpa `[http_service]` publik) agar dapat dijangkau lewat `http://airami-ml.internal:8001`.

## 5. Catatan Keamanan & Backup

- **Yang terbuka dan yang terkunci:** halaman publik hanya memakai `/ws`, `/api/health`, `/api/status`, `/api/live`, `/api/history/summary`, dan `/api/assistant`. Selain itu (perintah alat, simulator, rekaman, dataset, model, riwayat mentah) wajib menyertakan header `X-Control-Password`. Tanpa `AIRAMI_CONTROL_PASSWORD`, semuanya terbuka.
- **Percobaan password:** 10 kali salah dalam 15 menit memblokir alamat IP tersebut selama jendela waktu itu.
- **Batas Tanya AI:** `AIRAMI_ASSISTANT_HOURLY_LIMIT` (default 10 pertanyaan per pengunjung per jam) dan `AIRAMI_ASSISTANT_DAILY_LIMIT` (default 200 per hari untuk semua pengunjung) menjaga biaya LLM. Isi `0` untuk mematikan asisten bagi publik.
- **Alamat pengunjung:** batas per pengunjung membaca header dari `AIRAMI_CLIENT_IP_HEADER`. Nilainya sudah diatur untuk Fly.io (`fly.toml`) dan Caddy (`docker-compose.yml`). Di platform lain, isi dengan header yang selalu ditimpa oleh proxy, karena header yang bisa dikirim pengunjung akan mudah dipalsukan.
- **Backup SQLite WAL:** Gunakan `sqlite3 /data/airami.db ".backup '/data/backup.db'"` di dalam container `api` (jangan menyalin file `.db` mentah saat WAL aktif menulis).
- **Sinkronisasi model edge:** Saat mengekspor `edge_model.py` dari container `ml`, hasil tersimpan di volume `airami_edge` (`/edge/edge_model.py`) — unduh melalui tombol download di `/admin/model` atau `docker compose cp ml:/edge/edge_model.py ./edge_model.py`.
