<script lang="ts">
	import { i18n } from '$lib/i18n/i18n.svelte';
	import type { Point } from '$lib/insights';
	import { smoothPath } from '$lib/smooth-path';

	/** Smoke level over time, drawn over the low / medium / high zones instead of a numeric axis. */
	let { points }: { points: Point[] } = $props();

	const HEIGHT = 168;
	const LABELS_WIDTH = 64;
	let width = $state(0);

	const zones = $derived([
		{ from: 60, to: 100, label: i18n.t.status.smokeLevels.high, color: 'var(--led-bahaya)' },
		{ from: 30, to: 60, label: i18n.t.status.smokeLevels.medium, color: 'var(--led-beresiko)' },
		{ from: 0, to: 30, label: i18n.t.status.smokeLevels.low, color: 'var(--led-aman)' }
	]);

	const bottom = HEIGHT - 24;
	const y = (sg: number) => bottom - (Math.min(100, Math.max(0, sg)) / 100) * (bottom - 2);

	const line = $derived.by(() => {
		if (points.length < 2 || width === 0) return null;
		const start = points[0].ts;
		const span = points[points.length - 1].ts - start;
		const x = (ts: number) => LABELS_WIDTH + ((ts - start) / span) * (width - LABELS_WIDTH - 8);
		return points.map((p): [number, number] => [x(p.ts), y(p.value)]);
	});
</script>

<div bind:clientWidth={width} class="w-full min-w-0 overflow-hidden" style="height: {HEIGHT}px">
	{#if width > 0}
		<svg {width} height={HEIGHT} role="img" aria-label={i18n.t.status.trend} class="block">
			{#each zones as zone (zone.from)}
				<rect
					x={LABELS_WIDTH}
					y={y(zone.to) + 1}
					width={width - LABELS_WIDTH}
					height={y(zone.from) - y(zone.to) - 2}
					rx="6"
					fill={zone.color}
					opacity="0.14"
				/>
				<text x="0" y={(y(zone.from) + y(zone.to)) / 2 + 5} font-size="14" fill="var(--muted)">{zone.label}</text>
			{/each}
			{#if line}
				<path d={smoothPath(line)} fill="none" stroke="var(--fg)" stroke-width="2.5" stroke-linecap="round" />
				<circle cx={line[line.length - 1][0]} cy={line[line.length - 1][1]} r="5" fill="var(--fg)" stroke="var(--popup)" stroke-width="2" />
				<text x={LABELS_WIDTH} y={HEIGHT - 4} font-size="14" fill="var(--muted)">{i18n.time(points[0].ts)}</text>
				<text x={width - 2} y={HEIGHT - 4} font-size="14" text-anchor="end" fill="var(--muted)">{i18n.time(points[points.length - 1].ts)}</text>
			{/if}
		</svg>
	{/if}
</div>
