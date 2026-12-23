<script lang="ts">
	import type { TelemetryRow } from '$lib/types';

	let {
		latest,
		modelOutdated = false
	}: {
		latest: TelemetryRow | null;
		modelOutdated?: boolean;
	} = $props();

	const facts = $derived([
		{ label: 'Mode', value: latest?.mode },
		{ label: 'LED', value: latest?.led },
		{ label: 'Vent', value: latest?.vent },
		{ label: 'Fan', value: latest?.fan == null ? null : latest.fan ? 'On' : 'Off' }
	]);
</script>

<div class="flex h-full flex-col gap-3">
	<div class="flex items-center justify-between">
		<h3 class="eyebrow">Device state</h3>
		{#if latest?.engine}
			<span class="pill tabular font-medium">{latest.engine}</span>
		{/if}
	</div>

	<dl class="divide-y divide-[var(--line)]">
		{#each facts as fact (fact.label)}
			<div class="flex items-center justify-between py-2.5">
				<dt class="text-[var(--muted)]">{fact.label}</dt>
				<dd class="tabular font-medium">{fact.value ?? '–'}</dd>
			</div>
		{/each}
	</dl>

	{#if latest?.engine === 'wrs-fallback'}
		<p class="notice tone-beresiko mt-auto">ESP32 is running the WRS rule fallback (no edge_model.py loaded).</p>
	{:else if modelOutdated}
		<p class="notice tone-beresiko mt-auto">
			ESP32 runs an older model version than the dashboard. Re-export and deploy edge_model.py.
		</p>
	{/if}
</div>
