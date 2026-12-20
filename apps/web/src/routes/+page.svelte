<script lang="ts">
	import { realtime } from '$lib/realtime.svelte';
	import { updateSimulator } from '$lib/api';
	import LedPanel from '$lib/components/LedPanel.svelte';

	let starting = $state(false);

	async function startDemo() {
		starting = true;
		try {
			realtime.status = await updateSimulator({ running: true, scenario: 'Clean air' });
		} finally {
			starting = false;
		}
	}

	const latest = $derived(realtime.latest);
	const synthetic = $derived(Boolean(realtime.metrics?.classifier?.synthetic));
</script>

<svelte:head>
	<title>Airami — Realtime Indoor Smoke Monitor</title>
</svelte:head>

<section class="grid min-h-[calc(100dvh-10rem)] grid-cols-1 items-center gap-10 py-6 lg:grid-cols-12 lg:gap-12">
	<div class="flex flex-col items-start gap-6 lg:col-span-7">
		<div class="inline-flex items-center gap-2 rounded-full border border-[var(--border)] bg-[var(--surface)] px-3 py-1 text-xs text-[var(--muted)]">
			<span
				class="h-2 w-2 rounded-full"
				style="background-color: {realtime.connected && !realtime.isOffline ? 'var(--led-aman)' : 'var(--muted)'}"
			></span>
			<span>Indoor smoke-exposure mitigation · Edge-AIoT</span>
		</div>

		<h1 class="text-4xl font-semibold tracking-tight leading-[1.08] text-[var(--fg)] sm:text-5xl">
			Air quality telemetry built for instant decisions.
		</h1>

		<p class="max-w-[58ch] text-base leading-relaxed text-[var(--muted)]">
			Airami monitors temperature, humidity, combustion gas (MQ-2), and haze visibility from an
			ESP32 node running a compact Random Forest classifier on-device. Readings stream over a
			Rust WebSocket hub and pair with a 5-minute forecast from scikit-learn.
		</p>

		<div class="flex flex-wrap items-center gap-3 pt-1">
			<a
				href="/live"
				class="inline-flex items-center justify-center rounded-lg bg-[var(--accent)] px-4 py-2.5 text-sm font-medium text-white transition hover:bg-[var(--accent-hover)] active:scale-[0.98]"
			>
				Open live monitor
			</a>
			<a
				href="/history"
				class="inline-flex items-center justify-center rounded-lg border border-[var(--border)] bg-[var(--surface)] px-4 py-2.5 text-sm font-medium text-[var(--fg)] transition hover:bg-[var(--surface-2)] active:scale-[0.98]"
			>
				View history
			</a>
			{#if !realtime.status?.simulator_running}
				<button
					type="button"
					onclick={startDemo}
					disabled={starting || !realtime.connected}
					class="cursor-pointer rounded-lg px-3 py-2.5 text-sm font-medium text-[var(--accent-text)] transition hover:bg-[var(--surface-2)] disabled:cursor-not-allowed disabled:opacity-50"
				>
					{starting ? 'Starting…' : 'Try simulation'}
				</button>
			{/if}
		</div>

		<div class="mt-4 grid w-full grid-cols-1 gap-6 border-t border-[var(--border)] pt-6 sm:grid-cols-3">
			<div>
				<div class="text-xs font-medium tracking-wide text-[var(--muted)] uppercase">Edge Node</div>
				<p class="mt-1 text-sm text-[var(--fg)]">ESP32 MicroPython</p>
				<p class="mt-0.5 text-xs text-[var(--muted)]">On-device Random Forest with WRS rule fallback.</p>
			</div>
			<div>
				<div class="text-xs font-medium tracking-wide text-[var(--muted)] uppercase">Realtime Hub</div>
				<p class="mt-1 text-sm text-[var(--fg)]">Rust Axum + WebSocket</p>
				<p class="mt-0.5 text-xs text-[var(--muted)]">MQTT TLS ingest, SQLite WAL, zero-poll push.</p>
			</div>
			<div>
				<div class="text-xs font-medium tracking-wide text-[var(--muted)] uppercase">Forecasting</div>
				<p class="mt-1 text-sm text-[var(--fg)]">Python ML Sidecar</p>
				<p class="mt-0.5 text-xs text-[var(--muted)]">5-minute trend prediction for class, °C, and SG.</p>
			</div>
		</div>
	</div>

	<div class="lg:col-span-5">
		<div class="rounded-xl border border-[var(--border)] bg-[var(--surface)] p-5 sm:p-6">
			<div class="mb-4 flex items-center justify-between gap-2 border-b border-[var(--border)] pb-3">
				<span class="text-xs font-medium tracking-wide text-[var(--muted)] uppercase">Live Snapshot</span>
				<span class="tabular text-[11px] text-[var(--muted)]">
					{#if realtime.latest}
						{realtime.latest.source === 'sim' ? 'Simulation' : 'ESP32'}
						· {realtime.ageSec !== null ? `${Math.round(realtime.ageSec)}s ago` : '–'}
					{:else}
						Waiting for data
					{/if}
				</span>
			</div>

			<LedPanel
				prediction={latest?.prediction ?? null}
				confidence={latest?.confidence ?? null}
				probabilities={latest?.probabilities ?? null}
				inference={latest?.inference ?? null}
				{synthetic}
				compact={true}
			/>

			<div class="mt-6 grid grid-cols-2 gap-4 border-t border-[var(--border)] pt-5">
				<div>
					<div class="text-[11px] text-[var(--muted)]">Temperature</div>
					<div class="tabular mt-0.5 text-2xl font-medium text-[var(--fg)]">
						{latest?.temperature != null ? `${latest.temperature.toFixed(1)}°C` : '–'}
					</div>
				</div>
				<div>
					<div class="text-[11px] text-[var(--muted)]">Humidity</div>
					<div class="tabular mt-0.5 text-2xl font-medium text-[var(--fg)]">
						{latest?.humidity != null ? `${Math.round(latest.humidity)}%` : '–'}
					</div>
				</div>
				<div>
					<div class="text-[11px] text-[var(--muted)]">Gas Score (SG)</div>
					<div class="tabular mt-0.5 text-2xl font-medium text-[var(--fg)]">
						{latest?.sg != null ? Math.round(latest.sg) : '–'}
					</div>
				</div>
				<div>
					<div class="text-[11px] text-[var(--muted)]">Push Latency</div>
					<div class="tabular mt-0.5 text-2xl font-medium text-[var(--fg)]">
						{realtime.latencyMs !== null ? `${realtime.latencyMs}ms` : '–'}
					</div>
				</div>
			</div>

			{#if realtime.forecast}
				<div class="mt-5 flex items-center justify-between rounded-lg border border-[var(--border)] bg-[var(--surface-2)] px-3.5 py-2.5 text-xs">
					<span class="text-[var(--muted)]">5-minute forecast</span>
					<span class="tabular font-medium text-[var(--fg)]">
						{realtime.forecast.label} ({Math.round(realtime.forecast.confidence * 100)}%)
					</span>
				</div>
			{/if}
		</div>
	</div>
</section>
