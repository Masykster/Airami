<script lang="ts">
	import uPlot from 'uplot';
	import 'uplot/dist/uPlot.min.css';
	import { onMount } from 'svelte';
	import { formatClock } from '$lib/format';
	import { LABELS, LABEL_COLOR, type Label } from '$lib/types';

	export interface ChartSeries {
		label: string;
		values: Array<number | null>;
		/** CSS colour; `var(--token)` follows the theme */
		color: string;
		width?: number;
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
		forecastPoint = null,
		step = null
	}: {
		title?: string;
		timestamps: number[];
		series: ChartSeries[];
		height?: number;
		unit?: string;
		digits?: number;
		yRange?: [number, number] | null;
		/** Condition per timestamp, drawn as a coloured strip under the plot */
		conditions?: Array<Label | null> | null;
		/** Continues the first series as a dashed line */
		forecastPoint?: { ts: number; value: number } | null;
		/** Seconds between points when they form an even grid; nulls then mean "no data" and break the line */
		step?: number | null;
	} = $props();

	let container: HTMLDivElement | undefined = $state();
	let chart: uPlot | null = null;
	let isDark = $state(typeof document !== 'undefined' && document.documentElement.classList.contains('dark'));

	const STRIP_HEIGHT = 5;
	/** Longer pauses count as "no data"; matches SESSION_GAP_S in services/api */
	const MAX_GAP_S = 30;

	/** Canvas cannot use CSS variables, so resolve them against the current theme. */
	function cssColor(color: string): string {
		const token = color.match(/^var\((--[\w-]+)\)$/)?.[1];
		return token ? getComputedStyle(document.documentElement).getPropertyValue(token).trim() : color;
	}

	function formatValue(v: number | null | undefined): string {
		return v == null ? '–' : `${v.toFixed(digits)}${unit}`;
	}

	function chartHeight(width: number): number {
		return width < 520 ? Math.min(height, 190) : height;
	}

	function buildData(): uPlot.AlignedData {
		const columns: Array<Array<number | null>> = [[...timestamps], ...series.map((s) => [...s.values])];
		if (forecastPoint) {
			const last = timestamps.length - 1;
			columns.push(timestamps.map((_, i) => (i === last ? series[0].values[last] : null)));
			columns.forEach((column, i) => {
				if (i === 0) column.push(forecastPoint.ts);
				else column.push(i === columns.length - 1 ? forecastPoint.value : null);
			});
		}
		return columns as uPlot.AlignedData;
	}

	function drawConditions(u: uPlot) {
		if (!conditions || conditions.length !== timestamps.length) return;
		const { ctx, bbox } = u;
		const ratio = uPlot.pxRatio;
		const y = bbox.top + bbox.height + 4 * ratio;
		const colors = LABELS.map((l) => cssColor(LABEL_COLOR[l]));
		let start = 0;
		ctx.save();
		for (let i = 1; i <= conditions.length; i++) {
			const last = timestamps[i - 1];
			const next = timestamps[i] ?? Infinity;
			const continuous = next - last <= Math.max(MAX_GAP_S, (step ?? 0) * 1.5);
			if (continuous && conditions[i] === conditions[start]) continue;
			const label = conditions[start];
			if (label) {
				const from = u.valToPos(timestamps[start], 'x', true);
				const to = u.valToPos(continuous ? next : last, 'x', true);
				ctx.fillStyle = colors[LABELS.indexOf(label)];
				ctx.fillRect(from, y, Math.max(ratio, to - from), STRIP_HEIGHT * ratio);
			}
			start = i;
		}
		ctx.restore();
	}

	function buildOptions(width: number): uPlot.Options {
		const axis = cssColor('var(--axis)');
		const grid = cssColor('var(--grid)');
		const colors = series.map((s) => cssColor(s.color));
		const last = timestamps.length - 1;

		const plotted: uPlot.Series[] = series.map((s, i) => ({
			label: s.label,
			stroke: colors[i],
			width: s.width ?? 1.75,
			spanGaps: step === null,
			points: { show: false },
			// Without a hovered point the legend shows the latest reading
			value: (_u, v, _i, hovered) => formatValue(hovered === null ? s.values[last] : v)
		}));
		if (forecastPoint) {
			colors.push(colors[0]);
			plotted.push({
				label: '+5 min',
				stroke: colors[0],
				width: 1.5,
				dash: [4, 4],
				points: { show: true, filter: () => [last + 1], size: 7, width: 1.5, stroke: colors[0], fill: colors[0] },
				value: () => formatValue(forecastPoint.value)
			});
		}

		return {
			width,
			height: chartHeight(width),
			padding: [8, 18, 0, 0], // right: half a time label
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
					stroke: axis,
					grid: { show: false },
					ticks: { show: false },
					gap: conditions ? STRIP_HEIGHT + 10 : 8,
					size: conditions ? 34 : 28,
					font: '11px "IBM Plex Mono", monospace',
					values: (_u, ticks) => ticks.map(formatClock)
				},
				{
					stroke: axis,
					grid: { show: true, stroke: grid, width: 1 },
					ticks: { show: false },
					gap: 6,
					size: 40,
					font: '11px "IBM Plex Mono", monospace',
					values: (_u, ticks, _axis, _space, step) => ticks.map((v) => v.toFixed(Number.isInteger(step) ? 0 : 1))
				}
			],
			legend: {
				markers: { width: 0, fill: (_u, i) => colors[i - 1] }
			},
			series: [
				{
					label: '',
					value: (_u, v, _i, hovered) =>
						new Date((hovered === null ? timestamps[last] : v) * 1000).toLocaleTimeString('en-GB', { hour12: false })
				},
				...plotted
			],
			hooks: { draw: [drawConditions] }
		};
	}

	onMount(() => {
		const root = document.documentElement;
		const observer = new MutationObserver(() => (isDark = root.classList.contains('dark')));
		observer.observe(root, { attributes: true, attributeFilter: ['class'] });
		return () => observer.disconnect();
	});

	$effect(() => {
		if (!container) return;
		void isDark; // rebuild on theme change: colours are baked into the canvas
		chart = new uPlot(buildOptions(container.clientWidth), buildData(), container);
		return () => {
			chart?.destroy();
			chart = null;
		};
	});

	$effect(() => {
		if (!container) return;
		const observer = new ResizeObserver(([entry]) => {
			const width = Math.floor(entry.contentRect.width);
			if (width > 0) chart?.setSize({ width, height: chartHeight(width) });
		});
		observer.observe(container);
		return () => observer.disconnect();
	});
</script>

<div class="w-full min-w-0">
	{#if title}
		<h4 class="mb-2 text-xs font-medium text-[var(--muted)]">{title}</h4>
	{/if}

	{#if timestamps.length < 2}
		<div
			class="well grid place-items-center border-dashed text-xs text-[var(--muted)] max-sm:max-h-[190px]"
			style="height: {height}px"
		>
			Waiting for more samples to plot time-series
		</div>
	{:else}
		<div bind:this={container} class="w-full overflow-hidden"></div>
	{/if}
</div>
