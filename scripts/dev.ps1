# Airami Monorepo local dev launcher
# Starts:
#   1. services/ml  (Python FastAPI ML sidecar)  -> http://127.0.0.1:8001 (reads services/ml/.env)
#   2. services/api (Rust Axum realtime hub)     -> http://127.0.0.1:8080 (reads services/api/.env, WS: /ws)
#   3. apps/web     (SvelteKit 5 + uPlot dev)    -> http://localhost:5173 (reads apps/web/.env)
#
# Press Ctrl+C or close the spawned windows to stop.

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot

Write-Host "Starting Airami local stack from $Root..." -ForegroundColor Cyan

foreach ($svc in @("services\ml", "services\api", "apps\web")) {
    $envFile = Join-Path $Root "$svc\.env"
    $exampleFile = Join-Path $Root "$svc\.env.example"
    if (-not (Test-Path $envFile) -and (Test-Path $exampleFile)) {
        Write-Warning "Missing $svc\.env — copy from $svc\.env.example to customize."
    }
}

Start-Process powershell -ArgumentList "-NoExit", "-Command", "Set-Location '$Root\services\ml'; uv run uvicorn main:app --host 127.0.0.1 --port 8001"
Start-Sleep -Seconds 2

Start-Process powershell -ArgumentList "-NoExit", "-Command", "Set-Location '$Root\services\api'; cargo run --offline"
Start-Sleep -Seconds 2

Start-Process powershell -ArgumentList "-NoExit", "-Command", "Set-Location '$Root\apps\web'; bun run dev"

Write-Host "Launched all 3 services. Open http://localhost:5173" -ForegroundColor Green
