<script lang="ts">
	import { formatDuration } from '$lib/format';
	import { realtime } from '$lib/realtime.svelte';

	const latest = $derived(realtime.latest);
</script>

<p class="mt-1 text-xs text-[var(--muted)]">
	{#if latest}
		{latest.source === 'sim' ? 'Simulation' : 'ESP32'} · updated {formatDuration(realtime.ageSec ?? 0)} ago
		{#if realtime.connected && realtime.latencyMs !== null}
			· push latency <span class="tabular text-[var(--fg)]">{realtime.latencyMs} ms</span>
		{:else if realtime.reconnecting}
			· reconnecting to the server…
		{/if}
	{:else if realtime.connected}
		Waiting for the first reading
	{:else}
		Connecting to the Airami server…
	{/if}
</p>
