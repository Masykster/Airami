<script lang="ts">
	import type { ModelMetrics, TelemetryRow } from '$lib/types';

	let {
		latest,
		metrics = null
	}: {
		latest: TelemetryRow | null;
		metrics?: ModelMetrics | null;
	} = $props();

	const fanLabel = $derived(
		latest?.fan == null ? '–' : latest.fan ? 'On' : 'Off'
	);
	const modelOutdated = $derived(
		Boolean(
			latest?.device_model &&
				metrics?.classifier?.trained_at &&
				latest.device_model !== metrics.classifier.trained_at
		)
	);
</script>

<div class="flex flex-col gap-3">
	<div class="flex items-center justify-between">
		<h3 class="text-xs font-medium tracking-wide text-[var(--muted)] uppercase">Device state</h3>
		{#if latest?.engine}
			<span class="tabular rounded border border-[var(--border)] bg-[var(--surface-2)] px-1.5 py-0.5 text-[10px] text-[var(--muted)]">
				{latest.engine}
			</span>
		{/if}
	</div>

	<dl class="divide-y divide-[var(--border)] text-sm">
		<div class="flex items-center justify-between py-2">
			<dt class="text-[var(--muted)]">Mode</dt>
			<dd class="tabular font-medium text-[var(--fg)]">{latest?.mode ?? '–'}</dd>
		</div>
		<div class="flex items-center justify-between py-2">
			<dt class="text-[var(--muted)]">LED</dt>
			<dd class="tabular font-medium text-[var(--fg)]">{latest?.led ?? '–'}</dd>
		</div>
		<div class="flex items-center justify-between py-2">
			<dt class="text-[var(--muted)]">Vent</dt>
			<dd class="tabular font-medium text-[var(--fg)]">
				{latest?.vent ?? '–'}
			</dd>
		</div>
		<div class="flex items-center justify-between py-2">
			<dt class="text-[var(--muted)]">Fan</dt>
			<dd class="tabular font-medium text-[var(--fg)]">{fanLabel}</dd>
		</div>
	</dl>

	{#if latest?.engine === 'wrs-fallback'}
		<p class="rounded-lg border border-[var(--led-beresiko)]/40 bg-[var(--led-beresiko)]/10 px-3 py-2 text-xs text-[var(--led-beresiko-text)]">
			ESP32 is running the WRS rule fallback (no edge_model.py loaded).
		</p>
	{:else if modelOutdated}
		<p class="rounded-lg border border-[var(--led-beresiko)]/40 bg-[var(--led-beresiko)]/10 px-3 py-2 text-xs text-[var(--led-beresiko-text)]">
			ESP32 runs an older model version than the dashboard. Re-export and deploy edge_model.py.
		</p>
	{/if}
</div>
