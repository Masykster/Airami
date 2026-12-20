<script lang="ts">
	import uPlot from 'uplot';
	import 'uplot/dist/uPlot.min.css';
	import { onMount } from 'svelte';
	import { LABEL_HEX, type Label } from '$lib/types';

	export interface ChartSeries {
		label: string;
		values: Array<number | null>;
		color: string;
		width?: number;
		dash?: number[];
	}

	let {
		title = '',
		timestamps = [],
		series = [],
		height = 220,
		unit = '',
		digits = 0,
		yRange = null,
		conditions = null,
		forecastPoint = null
	}: {
		title?: string;
		timestamps: number[];
		series: ChartSeries[];
		height?: number;
		unit?: string;
		digits?: number;
		yRange?: [number, number] | null;
		conditions?: Array<Label | null> | null;
		forecastPoint?: { ts: number; value: number; color?: string } | null;
	} = $props();

	let container: HTMLDivElement | undefined = $state();
	let chart: uPlot | null = null;
	let resizeObserver: ResizeObserver | null = null;
	let themeObserver: MutationObserver | null = null;
	let isDark = $state(true);

	function readTheme() {
		if (typeof document === 'undefined') return;
		isDark = document.documentElement.classList.contains('dark');
	}

	function buildData(): uPlot.AlignedData {
		const ts = [...timestamps];
		const cols: Array<Array<number | null>> = series.map((s) => [...s.values]);
		if (forecastPoint && ts.length > 0 && series.length > 0) {
			ts.push(forecastPoint.ts);
			cols.forEach((col, i) => {
				if (i === 0) col.push(forecastPoint.value);
				else col.push(null);
			});
		}
		return [ts, ...cols] as uPlot.AlignedData;
	}

	function buildOptions(width: number): uPlot.Options {
		const axisColor = isDark ? '#8c8c96' : '#52525b';
		const gridColor = isDark ? 'rgba(255,255,255,0.07)' : 'rgba(24,24,27,0.08)';
		const hasForecast = Boolean(forecastPoint && timestamps.length > 0);
		const lastIdx = timestamps.length - 1;

		const uSeries: uPlot.Series[] = [
			{
				label: 'Time',
				value: (_u, v) => {
					if (v == null) return '–';
					const d = new Date(v * 1000);
					return d.toLocaleTimeString('en-GB', { hour12: false });
				}
			},
			...series.map((s, idx) => ({
				label: s.label,
				stroke: s.color,
				width: s.width ?? 1.75,
				dash: s.dash,
				spanGaps: true,
				points: {
					show: hasForecast && idx === 0 ? (_u: uPlot, _si: number, i: number) => i >= lastIdx : false,
					size: 6,
					fill: s.color
				},
				value: (_u: uPlot, v: number | null) =>
					v == null ? '–' : `${v.toFixed(digits)}${unit}`
			}))
		];

		const hooks: uPlot.Hooks.Arrays = {};
		if (hasForecast) {
			hooks.draw = [
				(u) => {
					const ctx = u.ctx;
					const x0 = u.valToPos(timestamps[lastIdx], 'x', true);
					const x1 = u.valToPos(forecastPoint!.ts, 'x', true);
					const yVal = series[0].values[lastIdx];
					if (yVal == null) return;
					const y0 = u.valToPos(yVal, 'y', true);
					const y1 = u.valToPos(forecastPoint!.value, 'y', true);
					ctx.save();
					ctx.strokeStyle = forecastPoint!.color ?? (isDark ? '#8fb0f2' : '#2b63d9');
					ctx.lineWidth = 1.5;
					ctx.setLineDash([4, 4]);
					ctx.beginPath();
					ctx.moveTo(x0, y0);
					ctx.lineTo(x1, y1);
					ctx.stroke();
					ctx.setLineDash([]);
					ctx.fillStyle = forecastPoint!.color ?? (isDark ? '#8fb0f2' : '#2b63d9');
					ctx.beginPath();
					ctx.arc(x1, y1, 3.5, 0, Math.PI * 2);
					ctx.fill();
					ctx.restore();
				}
			];
		}

		return {
			width: Math.max(240, Math.floor(width)),
			height,
			padding: [10, 10, 0, 0],
			cursor: {
				drag: { x: false, y: false },
				points: { size: 6 }
			},
			scales: {
				x: { time: true },
				y: yRange ? { auto: false, range: yRange } : { auto: true }
			},
			axes: [
				{
					stroke: axisColor,
					grid: { show: false },
					ticks: { show: true, stroke: gridColor, size: 4 },
					font: '11px "IBM Plex Mono", monospace',
					values: (_u, vals) =>
						vals.map((v) =>
							new Date(v * 1000).toLocaleTimeString('en-GB', {
								hour: '2-digit',
								minute: '2-digit',
								hour12: false
							})
						)
				},
				{
					stroke: axisColor,
					grid: { show: true, stroke: gridColor, width: 1 },
					ticks: { show: false },
					size: 44,
					font: '11px "IBM Plex Mono", monospace',
					values: (_u, vals) => vals.map((v) => `${v.toFixed(digits > 0 && Math.abs(v) < 10 ? 1 : 0)}`)
				}
			],
			legend: { show: true, live: true },
			series: uSeries,
			hooks
		};
	}

	function recreateChart() {
		if (!container || timestamps.length < 2) {
			chart?.destroy();
			chart = null;
			return;
		}
		const width = container.clientWidth || 320;
		chart?.destroy();
		chart = new uPlot(buildOptions(width), buildData(), container);
	}

	onMount(() => {
		readTheme();
		recreateChart();
		if (container) {
			resizeObserver = new ResizeObserver((entries) => {
				const w = entries[0]?.contentRect.width ?? 0;
				if (chart && w > 0) {
					chart.setSize({ width: Math.floor(w), height });
				}
			});
			resizeObserver.observe(container);
		}
		themeObserver = new MutationObserver(() => {
			const prev = isDark;
			readTheme();
			if (prev !== isDark) recreateChart();
		});
		themeObserver.observe(document.documentElement, {
			attributes: true,
			attributeFilter: ['class']
		});
		return () => {
			resizeObserver?.disconnect();
			themeObserver?.disconnect();
			chart?.destroy();
			chart = null;
		};
	});

	$effect(() => {
		// Track reactive inputs explicitly
		const _len = timestamps.length;
		const _fc = forecastPoint?.ts ?? null;
		const _fv = forecastPoint?.value ?? null;
		const _seriesKey = series.map((s) => `${s.label}:${s.values[s.values.length - 1]}`).join('|');
		void _len;
		void _fc;
		void _fv;
		void _seriesKey;
		if (!container) return;
		recreateChart();
	});
</script>

<div class="w-full">
	{#if title}
		<div class="mb-2 flex items-center justify-between gap-2">
			<h4 class="text-xs font-medium tracking-wide text-[var(--muted)] uppercase">{title}</h4>
			{#if forecastPoint}
				<span class="tabular text-[11px] text-[var(--accent-text)]">
					+5m → {forecastPoint.value.toFixed(digits)}{unit}
				</span>
			{/if}
		</div>
	{/if}

	{#if timestamps.length < 2}
		<div
			class="flex items-center justify-center rounded-lg border border-dashed border-[var(--border)] text-xs text-[var(--muted)]"
			style="height: {height}px"
		>
			Waiting for more samples to plot time-series
		</div>
	{:else}
		<div bind:this={container} class="w-full overflow-hidden"></div>
		{#if conditions && conditions.length === timestamps.length}
			<div
				class="mt-1.5 flex h-1.5 w-full overflow-hidden rounded-full bg-[var(--surface-2)]"
				aria-label="Condition timeline"
			>
				{#each conditions as c, i (i)}
					<div
						class="h-full flex-1"
						style="background-color: {c ? LABEL_HEX[c] : 'transparent'}"
						title={c ?? 'No prediction'}
					></div>
				{/each}
			</div>
		{/if}
	{/if}
</div>
