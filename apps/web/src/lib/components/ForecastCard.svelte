<script lang="ts">
	import { LABELS, LABEL_COLOR, LABEL_TEXT_COLOR, type ForecastSnapshot, type TelemetryRow } from '$lib/types';

	let {
		forecast,
		latest
	}: {
		forecast: ForecastSnapshot | null;
		latest: TelemetryRow | null;
	} = $props();

	function fmtDelta(future: number, now: number | null | undefined, digits: number, unit: string): string {
		if (now == null) return 'vs now';
		const d = future - now;
		if (Math.abs(d) < 0.05) return 'steady vs now';
		return `${d > 0 ? '+' : ''}${d.toFixed(digits)}${unit} vs now`;
	}

	const worsens = $derived(
		Boolean(
			forecast &&
				latest?.prediction &&
				LABELS.indexOf(forecast.label) > LABELS.indexOf(latest.prediction)
		)
	);
</script>

<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-4 sm:p-5">
	<div class="flex flex-wrap items-center justify-between gap-2">
		<h3 class="text-xs font-medium tracking-wide text-[var(--muted)] uppercase">
			Forecast · in 5 minutes
		</h3>
		{#if forecast}
			<span class="tabular text-[11px] text-[var(--muted)]">
				Target {new Date(forecast.at_ts * 1000).toLocaleTimeString('en-GB', { hour: '2-digit', minute: '2-digit', hour12: false })}
			</span>
		{/if}
	</div>

	{#if forecast}
		<div class="mt-4 grid grid-cols-1 gap-4 sm:grid-cols-3 sm:divide-x sm:divide-[var(--border)]">
			<div class="flex items-center gap-3">
				<span
					class="h-3 w-3 shrink-0 rounded-full"
					style="background-color: {LABEL_COLOR[forecast.label]}"
				></span>
				<div>
					<div class="text-lg font-semibold leading-tight" style="color: {LABEL_TEXT_COLOR[forecast.label]}">
						{forecast.label}
					</div>
					<div class="tabular text-xs text-[var(--muted)]">
						{Math.round(forecast.confidence * 100)}% confidence
					</div>
				</div>
			</div>

			<div class="sm:pl-5">
				<div class="text-xs text-[var(--muted)]">Temperature</div>
				<div class="tabular mt-0.5 text-2xl font-medium text-[var(--fg)]">
					{forecast.values.temperature.toFixed(1)}<span class="ml-0.5 text-sm text-[var(--muted)]">°C</span>
				</div>
				<div class="tabular text-xs text-[var(--muted)]">
					{fmtDelta(forecast.values.temperature, latest?.temperature, 1, ' °C')}
				</div>
			</div>

			<div class="sm:pl-5">
				<div class="text-xs text-[var(--muted)]">Gas score · SG</div>
				<div class="tabular mt-0.5 text-2xl font-medium text-[var(--fg)]">
					{Math.round(forecast.values.sg)}
				</div>
				<div class="tabular text-xs text-[var(--muted)]">
					{fmtDelta(forecast.values.sg, latest?.sg, 0, '')}
				</div>
			</div>
		</div>

		{#if worsens}
			<p class="mt-4 rounded-lg border border-[var(--led-beresiko)]/40 bg-[var(--led-beresiko)]/10 px-3 py-2 text-xs text-[var(--led-beresiko-text)]">
				Projected to worsen to <span class="font-semibold">{forecast.label}</span> within 5 minutes.
			</p>
		{/if}
	{:else}
		<p class="mt-2.5 text-xs leading-relaxed text-[var(--muted)]">
			Needs the Python ML sidecar (<code class="tabular">services/ml</code>) online and at least 2 minutes of continuous readings from the same source.
		</p>
	{/if}
</div>
