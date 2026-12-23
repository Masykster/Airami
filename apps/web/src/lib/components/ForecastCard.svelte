<script lang="ts">
	import { formatClock, formatPercent } from '$lib/format';
	import {
		LABELS,
		LABEL_COLOR,
		LABEL_TEXT_COLOR,
		LABEL_TONE,
		type ForecastSnapshot,
		type TelemetryRow
	} from '$lib/types';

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

<div class="card sm:p-5">
	<div class="flex flex-wrap items-center justify-between gap-2">
		<h3 class="eyebrow">Forecast · in 5 minutes</h3>
		{#if forecast}
			<span class="tabular text-[11.5px] text-[var(--muted)]">Target {formatClock(forecast.at_ts)}</span>
		{/if}
	</div>

	{#if forecast}
		<div class="mt-4 grid grid-cols-2 gap-4 sm:grid-cols-3">
			<div class="col-span-2 flex items-center gap-3 sm:col-span-1">
				<span class="h-3 w-3 shrink-0 rounded-full" style="background-color: {LABEL_COLOR[forecast.label]}"></span>
				<div>
					<div class="text-lg leading-tight font-semibold" style="color: {LABEL_TEXT_COLOR[forecast.label]}">
						{forecast.label}
					</div>
					<div class="tabular text-xs text-[var(--muted)]">{formatPercent(forecast.confidence)} confidence</div>
				</div>
			</div>

			<div>
				<div class="text-xs text-[var(--muted)]">Temperature</div>
				<div class="mt-0.5 text-[26px] leading-tight font-medium tracking-tight tabular-nums">
					{forecast.values.temperature.toFixed(1)}<span class="ml-0.5 text-sm text-[var(--muted)]">°C</span>
				</div>
				<div class="tabular mt-0.5 text-xs text-[var(--muted)]">
					{fmtDelta(forecast.values.temperature, latest?.temperature, 1, ' °C')}
				</div>
			</div>

			<div>
				<div class="text-xs text-[var(--muted)]">Gas score · SG</div>
				<div class="mt-0.5 text-[26px] leading-tight font-medium tracking-tight tabular-nums">
					{Math.round(forecast.values.sg)}
				</div>
				<div class="tabular mt-0.5 text-xs text-[var(--muted)]">
					{fmtDelta(forecast.values.sg, latest?.sg, 0, '')}
				</div>
			</div>
		</div>

		{#if worsens}
			<p class="notice {LABEL_TONE[forecast.label]} mt-4">
				Projected to worsen to <span class="font-semibold">{forecast.label}</span> within 5 minutes.
			</p>
		{/if}
	{:else}
		<p class="mt-2.5 text-xs leading-relaxed text-[var(--muted)]">
			Needs the Python ML sidecar (<code class="tabular">services/ml</code>) online and at least 2 minutes of continuous readings from the same source.
		</p>
	{/if}
</div>
