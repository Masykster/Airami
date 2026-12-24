<script lang="ts">
	import { download, fetchHistoryOverview, fetchRawHistory, historyCsvPath } from '$lib/api';
	import ConditionBar from '$lib/components/ConditionBar.svelte';
	import Icon, { type IconName } from '$lib/components/Icon.svelte';
	import StatCard from '$lib/components/StatCard.svelte';
	import UPlotChart from '$lib/components/UPlotChart.svelte';
	import { formatDateTime, formatPercent } from '$lib/format';
	import { evenSlots } from '$lib/insights';
	import { realtime } from '$lib/realtime.svelte';
	import type { HistoryOverview, TelemetryRow } from '$lib/types';

	const RANGES = [
		{ key: '15m', label: '15 min' },
		{ key: '1h', label: '1 hour' },
		{ key: '6h', label: '6 hours' },
		{ key: '24h', label: '24 hours' },
		{ key: '7d', label: '7 days' }
	];

	const SOURCES = [
		{ key: 'device', label: 'ESP32' },
		{ key: 'sim', label: 'Simulation' },
		{ key: 'all', label: 'All' }
	];

	const STATS: Array<{ key: string; label: string; unit: string; digits: number; icon: IconName }> = [
		{ key: 'temperature', label: 'Temperature', unit: '°C', digits: 1, icon: 'temperature' },
		{ key: 'humidity', label: 'Humidity', unit: '%', digits: 0, icon: 'humidity' },
		{ key: 'mq2', label: 'Gas · MQ-2 ADC', unit: '', digits: 0, icon: 'gas' },
		{ key: 'sg', label: 'Gas score · SG', unit: '', digits: 0, icon: 'gauge' }
	];

	let range = $state('24h');
	let source = $state<string>(realtime.latest?.source ?? 'device');
	let loading = $state(false);
	let error = $state<string | null>(null);
	let data = $state<HistoryOverview | null>(null);
	let rawRows = $state<TelemetryRow[] | null>(null);
	let showTable = $state(false);
	let openMenu = $state<'range' | 'source' | null>(null);

	function labelOf(options: { key: string; label: string }[], key: string): string {
		return options.find((o) => o.key === key)?.label ?? key;
	}

	$effect(() => {
		const r = range;
		const s = source;
		let cancelled = false;
		loading = true;
		error = null;
		rawRows = null;
		fetchHistoryOverview(r, s)
			.then((res) => {
				if (!cancelled) data = res;
			})
			.catch((err) => {
				if (!cancelled) error = err instanceof Error ? err.message : 'Failed to load history';
			})
			.finally(() => {
				if (!cancelled) loading = false;
			});
		return () => {
			cancelled = true;
		};
	});

	// The readings table is only fetched once it is opened
	$effect(() => {
		if (!showTable || rawRows) return;
		let cancelled = false;
		fetchRawHistory(range, source, 200)
			.then((res) => {
				if (!cancelled) rawRows = res.rows.toReversed();
			})
			.catch((err) => {
				if (!cancelled) error = err instanceof Error ? err.message : 'Failed to load readings';
			});
		return () => {
			cancelled = true;
		};
	});

	const readings = $derived(data?.summary.readings ?? 0);
	const slots = $derived(data ? evenSlots(data) : []);
	const timestamps = $derived(slots.map((s) => s.ts));
	const conditions = $derived(slots.map((s) => s.condition));

	async function downloadCsv() {
		error = null;
		try {
			await download(historyCsvPath(range, source));
		} catch (err) {
			error = err instanceof Error ? err.message : 'Download failed';
		}
	}
</script>

<svelte:head>
	<title>History — Airami Dev</title>
</svelte:head>

<svelte:window onkeydown={(e) => e.key === 'Escape' && (openMenu = null)} />

{#snippet filterMenu(kind: 'range' | 'source', title: string, options: { key: string; label: string }[], current: string, pick: (key: string) => void)}
	<div class="relative">
		<button
			type="button"
			onclick={() => (openMenu = openMenu === kind ? null : kind)}
			aria-haspopup="menu"
			aria-expanded={openMenu === kind}
			aria-label="{title}: {labelOf(options, current)}"
			class="btn btn-pill {openMenu === kind ? 'border-[var(--accent)]' : ''}"
		>
			{labelOf(options, current)}
			<Icon name="chevron" class="h-3.5 w-3.5 text-[var(--muted)]" />
		</button>

		{#if openMenu === kind}
			<!-- Backdrop: dimmed sheet overlay on mobile, invisible click-catcher on larger screens -->
			<button
				type="button"
				tabindex="-1"
				aria-label="Close {title.toLowerCase()} menu"
				class="scrim z-50 cursor-default sm:bg-transparent sm:backdrop-filter-none"
				onclick={() => (openMenu = null)}
			></button>
			<div
				role="menu"
				aria-label={title}
				class="sheet fixed inset-x-2 bottom-[calc(8px+env(safe-area-inset-bottom))] z-50 rounded-3xl px-2.5 pt-2 pb-3 sm:absolute sm:inset-x-auto sm:top-full sm:right-0 sm:bottom-auto sm:mt-1.5 sm:w-48 sm:rounded-2xl sm:p-1"
			>
				<div class="mx-auto mt-0.5 mb-2 h-1 w-9 rounded-full bg-[var(--line)] sm:hidden"></div>
				<p class="px-3 pt-1 pb-2 text-[11.5px] font-medium text-[var(--muted)] sm:px-2.5 sm:pb-1">{title}</p>
				{#each options as o (o.key)}
					<button
						type="button"
						role="menuitemradio"
						aria-checked={current === o.key}
						onclick={() => {
							pick(o.key);
							openMenu = null;
						}}
						class="flex w-full items-center justify-between rounded-xl px-3 py-3 text-left text-sm transition-colors sm:px-2.5 sm:py-1.5 sm:text-xs {current === o.key
							? 'bg-[var(--glass-hi)] font-medium text-[var(--fg)]'
							: 'text-[var(--muted)] hover:bg-[var(--well)] hover:text-[var(--fg)]'}"
					>
						<span>{o.label}</span>
						{#if current === o.key}
							<Icon name="check" class="h-4 w-4 text-[var(--accent-text)] sm:h-3.5 sm:w-3.5" />
						{/if}
					</button>
				{/each}
			</div>
		{/if}
	</div>
{/snippet}

<div class="flex flex-col gap-5">
	<div>
		<h1 class="page-title">History</h1>
		<p class="mt-1 text-xs text-[var(--muted)]">
			{#if data && readings > 0}
				<span class="tabular text-[var(--fg)]">{readings.toLocaleString('en-GB')}</span> readings ·
				{formatDateTime(data.slots[0].ts * 1000)} to {formatDateTime(data.slots[data.slots.length - 1].ts * 1000)}
			{:else if loading}
				Loading history…
			{:else}
				No readings in this window.
			{/if}
		</p>
	</div>

	<!-- Compact toolbar: export on the left, filters on the right -->
	<div class="flex items-center justify-between gap-2">
		<button type="button" onclick={downloadCsv} class="btn btn-pill">
			<Icon name="download" class="h-3.5 w-3.5 text-[var(--muted)]" />
			<span><span class="hidden min-[400px]:inline">Download&nbsp;</span>CSV</span>
		</button>

		<div class="flex items-center gap-2">
			{@render filterMenu('range', 'Time range', RANGES, range, (k) => (range = k))}
			{@render filterMenu('source', 'Source', SOURCES, source, (k) => (source = k))}
		</div>
	</div>

	{#if error}
		<p class="notice tone-bahaya" role="alert">{error}</p>
	{:else if loading && !data}
		<div class="grid grid-cols-2 gap-4 lg:grid-cols-4">
			{#each STATS as st (st.key)}
				<div class="card h-[118px] animate-pulse"></div>
			{/each}
		</div>
	{:else if data && readings === 0}
		<div class="card border-dashed p-10 text-center text-sm text-[var(--muted)]">
			No {labelOf(SOURCES, source)} readings in the last {labelOf(RANGES, range)}. Try another source or a longer time range.
		</div>
	{:else if data}
		<div class="grid grid-cols-2 gap-4 lg:grid-cols-4">
			{#each STATS as st (st.key)}
				<StatCard
					label={st.label}
					value={data.summary.fields[st.key]?.mean.toFixed(st.digits) ?? '–'}
					unit={st.unit}
					detail={data.summary.fields[st.key]
						? `Range ${data.summary.fields[st.key].min.toFixed(st.digits)}–${data.summary.fields[st.key].max.toFixed(st.digits)}`
						: 'No samples'}
					icon={st.icon}
				/>
			{/each}
		</div>

		{#if Object.keys(data.summary.predictions).length > 0}
			<div class="card">
				<ConditionBar title="Time in each condition" counts={data.summary.predictions} />
			</div>
		{/if}

		<div class="card sm:p-5">
			<UPlotChart
				title="Gas score (SG, 0–100)"
				{timestamps}
				series={[{ label: 'SG', values: slots.map((s) => s.sg), color: 'var(--accent)', width: 2 }]}
				height={240}
				yRange={[0, 100]}
				{conditions}
				step={data.slot_s}
			/>
		</div>

		<div class="grid grid-cols-1 gap-4 lg:grid-cols-2">
			<div class="card min-w-0">
				<UPlotChart
					title="Temperature (°C)"
					{timestamps}
					series={[{ label: 'Temp', values: slots.map((s) => s.temperature), color: 'var(--accent)' }]}
					height={200}
					step={data.slot_s}
					unit=" °C"
					digits={1}
				/>
			</div>
			<div class="card min-w-0">
				<UPlotChart
					title="Humidity (%)"
					{timestamps}
					series={[{ label: 'RH', values: slots.map((s) => s.humidity), color: 'var(--series-alt)' }]}
					height={200}
					step={data.slot_s}
					unit=" %"
					digits={0}
				/>
			</div>
		</div>

		<div class="card overflow-hidden p-0">
			<button
				type="button"
				onclick={() => (showTable = !showTable)}
				aria-expanded={showTable}
				class="flex w-full items-center justify-between px-4 py-3.5 text-left text-xs font-medium"
			>
				<span>Raw readings table (latest 200 rows)</span>
				<span class="text-[var(--muted)]">{showTable ? 'Hide' : 'Show'}</span>
			</button>

			{#if showTable}
				<div class="table-scroll border-t border-[var(--line)]">
					<table class="data-table">
						<thead>
							<tr>
								<th>Time</th>
								<th>Source</th>
								<th>Temp</th>
								<th>RH</th>
								<th>MQ-2</th>
								<th>SG</th>
								<th>Class</th>
								<th>Conf</th>
							</tr>
						</thead>
						<tbody>
							{#each rawRows ?? [] as r (r.id ?? r.ts)}
								<tr>
									<td class="text-[var(--muted)]">{formatDateTime(r.ts * 1000)}</td>
									<td>{r.source}</td>
									<td>{r.temperature?.toFixed(1) ?? '–'}</td>
									<td>{r.humidity?.toFixed(0) ?? '–'}</td>
									<td>{r.mq2?.toFixed(0) ?? '–'}</td>
									<td>{r.sg?.toFixed(1) ?? '–'}</td>
									<td>{r.prediction ?? '–'}</td>
									<td>{r.confidence != null ? formatPercent(r.confidence) : '–'}</td>
								</tr>
							{/each}
						</tbody>
					</table>
				</div>
			{/if}
		</div>
	{/if}
</div>
