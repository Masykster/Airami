<script lang="ts">
	import { formatClock } from '$lib/format';
	import type { Point } from '$lib/insights';

	let {
		points,
		height,
		minSpan,
		area = false,
		label
	}: {
		points: Point[];
		height: number;
		/** Smallest value range shown, so sensor noise on a calm signal stays flat */
		minSpan: number;
		/** Gradient fill, end marker and time labels */
		area?: boolean;
		label: string;
	} = $props();

	const uid = $props.id();
	let width = $state(0);

	const plot = $derived.by(() => {
		if (points.length < 2 || width === 0) return null;
		const values = points.map((p) => p.value);
		const min = Math.min(...values);
		const max = Math.max(...values);
		const span = Math.max(max - min, minSpan);
		const low = (min + max - span) / 2;
		const start = points[0].ts;
		const end = points[points.length - 1].ts;
		// Margins keep the stroke, the end marker and the time labels inside the drawing
		const left = 2;
		const right = width - (area ? 10 : 2);
		const top = area ? 10 : 2;
		const bottom = height - (area ? 24 : 2);
		const x = (ts: number) => left + ((ts - start) / (end - start)) * (right - left);
		const y = (value: number) => bottom - ((value - low) / span) * (bottom - top);
		const xy = points.map((p): [number, number] => [x(p.ts), y(p.value)]);

		const count = Math.min(6, Math.max(2, Math.floor(width / 60)));
		const ticks = Array.from({ length: count }, (_, i) => {
			const ts = start + ((end - start) * i) / (count - 1);
			const anchor = i === 0 ? 'start' : i === count - 1 ? 'end' : 'middle';
			return { x: x(ts), text: formatClock(ts), anchor } as const;
		}).filter((tick, i, all) => i === 0 || tick.text !== all[i - 1].text);

		return { line: smoothPath(xy), first: xy[0], last: xy[xy.length - 1], bottom, ticks };
	});

	/** Catmull-Rom spline through the points, as cubic Béziers */
	function smoothPath(xy: Array<[number, number]>): string {
		let d = `M${xy[0][0].toFixed(1)},${xy[0][1].toFixed(1)}`;
		for (let i = 0; i < xy.length - 1; i++) {
			const p0 = xy[i - 1] ?? xy[i];
			const p1 = xy[i];
			const p2 = xy[i + 1];
			const p3 = xy[i + 2] ?? p2;
			const c1 = [p1[0] + (p2[0] - p0[0]) / 6, p1[1] + (p2[1] - p0[1]) / 6];
			const c2 = [p2[0] - (p3[0] - p1[0]) / 6, p2[1] - (p3[1] - p1[1]) / 6];
			d += `C${[...c1, ...c2, ...p2].map((n) => n.toFixed(1)).join(',')}`;
		}
		return d;
	}
</script>

<div bind:clientWidth={width} class="w-full min-w-0 overflow-hidden" style="height: {height}px">
	{#if plot}
		<svg {width} {height} viewBox="0 0 {width} {height}" role="img" aria-label={label} class="block">
			{#if area}
				<defs>
					<linearGradient id="{uid}-fill" x1="0" y1="0" x2="0" y2="1">
						<stop offset="0" stop-color="var(--accent)" stop-opacity="0.45" />
						<stop offset="1" stop-color="var(--accent)" stop-opacity="0" />
					</linearGradient>
				</defs>
				<path
					d="{plot.line}L{plot.last[0]},{plot.bottom}L{plot.first[0]},{plot.bottom}Z"
					fill="url(#{uid}-fill)"
				/>
				<path d={plot.line} fill="none" stroke="var(--accent)" stroke-width="2.5" stroke-linecap="round" />
				<circle cx={plot.last[0]} cy={plot.last[1]} r="9" fill="var(--accent)" opacity="0.18" />
				<circle cx={plot.last[0]} cy={plot.last[1]} r="5" fill="var(--accent)" stroke="#fff" stroke-width="2" />
				{#each plot.ticks as tick (tick.text)}
					<text x={tick.x} y={height - 4} text-anchor={tick.anchor} font-size="10.5" fill="var(--axis)">{tick.text}</text>
				{/each}
			{:else}
				<path d={plot.line} fill="none" stroke="var(--fg)" stroke-opacity="0.72" stroke-width="1.6" stroke-linecap="round" />
			{/if}
		</svg>
	{:else if width > 0}
		<p class="grid h-full place-items-center text-xs text-[var(--muted)]">Waiting for more samples</p>
	{/if}
</div>
