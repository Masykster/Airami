<script lang="ts">
	import { fetchHistory, historyCsvUrl } from '$lib/api';
	import { handleDownloadClick } from '$lib/platform';
	import type { HistoryResponse } from '$lib/types';
	import ConditionBar from '$lib/components/ConditionBar.svelte';
	import UPlotChart from '$lib/components/UPlotChart.svelte';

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

	const STATS = [
		{ key: 'temperature', label: 'Temperature', unit: ' °C', digits: 1 },
		{ key: 'humidity', label: 'Humidity', unit: ' %', digits: 0 },
		{ key: 'mq2', label: 'Gas · MQ-2 ADC', unit: '', digits: 0 },
		{ key: 'sg', label: 'Gas score · SG', unit: '', digits: 0 }
	];

	let range = $state('24h');
	let source = $state('sim');
	let loading = $state(false);
	let error = $state<string | null>(null);
	let data = $state<HistoryResponse | null>(null);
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
		fetchHistory(r, s)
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

	const rows = $derived(data?.rows ?? []);
	const timestamps = $derived(rows.map((r) => r.ts));
	const conditions = $derived(rows.map((r) => r.prediction));
	const csvHref = $derived(historyCsvUrl(range, source));
</script>

<svelte:head>
	<title>History — Airami</title>
</svelte:head>

<svelte:window onkeydown={(e) => e.key === 'Escape' && (openMenu = null)} />

{#snippet chevron()}
	<svg class="h-3.5 w-3.5 text-[var(--muted)]" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">
		<path d="m6 9 6 6 6-6" />
	</svg>
{/snippet}

{#snippet filterMenu(kind: 'range' | 'source', title: string, options: { key: string; label: string }[], current: string, pick: (key: string) => void)}
	<div class="relative">
		<button
			type="button"
			onclick={() => (openMenu = openMenu === kind ? null : kind)}
			aria-haspopup="menu"
			aria-expanded={openMenu === kind}
			aria-label="{title}: {labelOf(options, current)}"
			class="inline-flex h-8 cursor-pointer items-center gap-1.5 rounded-lg border px-2.5 text-xs font-medium transition active:scale-[0.98] {openMenu === kind
				? 'border-[var(--accent)]/60 bg-[var(--surface-2)] text-[var(--fg)]'
				: 'border-[var(--border)] bg-[var(--surface)] text-[var(--fg)] hover:bg-[var(--surface-2)]'}"
		>
			<span class="whitespace-nowrap">{labelOf(options, current)}</span>
			{@render chevron()}
		</button>

		{#if openMenu === kind}
			<!-- Backdrop: dimmed sheet overlay on mobile, invisible click-catcher on larger screens -->
			<button
				type="button"
				tabindex="-1"
				aria-label="Close {title.toLowerCase()} menu"
				class="fixed inset-0 z-50 cursor-default bg-black/50 sm:bg-transparent"
				onclick={() => (openMenu = null)}
			></button>
			<div
				role="menu"
				aria-label={title}
				class="fixed inset-x-0 bottom-0 z-50 rounded-t-2xl border-t border-[var(--border)] bg-[var(--surface)] px-3 pt-2 pb-[calc(1rem+env(safe-area-inset-bottom))] shadow-xl sm:absolute sm:inset-x-auto sm:top-full sm:right-0 sm:bottom-auto sm:mt-1.5 sm:w-48 sm:rounded-xl sm:border sm:p-1 sm:shadow-lg"
			>
				<div class="mx-auto mb-2 h-1 w-9 rounded-full bg-[var(--border)] sm:hidden"></div>
				<p class="px-3 pt-1 pb-2 text-[11px] font-medium text-[var(--muted)] sm:px-2.5 sm:pb-1">{title}</p>
				{#each options as o (o.key)}
					<button
						type="button"
						role="menuitemradio"
						aria-checked={current === o.key}
						onclick={() => {
							pick(o.key);
							openMenu = null;
						}}
						class="flex w-full cursor-pointer items-center justify-between rounded-lg px-3 py-3 text-left text-sm transition-colors sm:px-2.5 sm:py-1.5 sm:text-xs {current === o.key
							? 'bg-[var(--surface-2)] font-medium text-[var(--fg)]'
							: 'text-[var(--muted)] hover:bg-[var(--surface-2)]/60 hover:text-[var(--fg)]'}"
					>
						<span>{o.label}</span>
						{#if current === o.key}
							<svg class="h-4 w-4 text-[var(--accent-text)] sm:h-3.5 sm:w-3.5" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.25" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">
								<path d="M20 6 9 17l-5-5" />
							</svg>
						{/if}
					</button>
				{/each}
			</div>
		{/if}
	</div>
{/snippet}

<div class="flex flex-col gap-5">
	<div>
		<h1 class="text-2xl font-semibold tracking-tight text-[var(--fg)]">History</h1>
		<p class="mt-1 text-xs text-[var(--muted)]">
			{#if data && rows.length > 0}
				<span class="tabular text-[var(--fg)]">{rows.length}</span> readings ·
				{new Date(rows[0].ts * 1000).toLocaleString('en-GB', { hour12: false })}
				to
				{new Date(rows[rows.length - 1].ts * 1000).toLocaleString('en-GB', { hour12: false })}
			{:else if loading}
				Loading history…
			{:else}
				No readings in this window.
			{/if}
		</p>
	</div>

	<!-- Compact toolbar: export on the left, filters on the right -->
	<div class="flex items-center justify-between gap-2">
		<a
			href={csvHref}
			download
			rel="external"
			onclick={(e) => handleDownloadClick(e, csvHref)}
			class="inline-flex h-8 shrink-0 items-center gap-1.5 rounded-lg border border-[var(--border)] bg-[var(--surface)] px-2.5 text-xs font-medium text-[var(--fg)] transition hover:bg-[var(--surface-2)] active:scale-[0.98]"
		>
			<svg class="h-3.5 w-3.5 text-[var(--muted)]" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">
				<path d="M12 3v12" /><path d="m7 10 5 5 5-5" /><path d="M5 21h14" />
			</svg>
			<span><span class="hidden min-[400px]:inline">Download </span>CSV</span>
		</a>

		<div class="flex items-center gap-2">
			{@render filterMenu('range', 'Time range', RANGES, range, (k) => (range = k))}
			{@render filterMenu('source', 'Source', SOURCES, source, (k) => (source = k))}
		</div>
	</div>

	{#if error}
		<div class="rounded-lg border border-[var(--led-bahaya)]/40 bg-[var(--led-bahaya)]/10 px-4 py-3 text-xs text-[var(--led-bahaya-text)]">
			{error}
		</div>
	{:else if loading && !data}
		<div class="grid grid-cols-2 gap-4 lg:grid-cols-4">
			{#each [1, 2, 3, 4] as k (k)}
				<div class="h-24 animate-pulse rounded-[10px] border border-[var(--border)] bg-[var(--surface)]"></div>
			{/each}
		</div>
	{:else if data && rows.length === 0}
		<div class="rounded-[10px] border border-dashed border-[var(--border)] bg-[var(--surface)] p-10 text-center text-sm text-[var(--muted)]">
			No {labelOf(SOURCES, source)} readings in the last {labelOf(RANGES, range)}. Try switching source to <strong>Simulation</strong> or expanding the time range.
		</div>
	{:else if data}
		<div class="grid grid-cols-2 gap-4 lg:grid-cols-4">
			{#each STATS as st (st.key)}
				<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-4">
					<div class="text-xs text-[var(--muted)]">{st.label}</div>
					<div class="tabular mt-1 text-2xl font-medium text-[var(--fg)]">
						{data.summary.fields[st.key] ? `${data.summary.fields[st.key].mean.toFixed(st.digits)}${st.unit}` : '–'}
					</div>
					<div class="tabular mt-1 text-[11px] text-[var(--muted)]">
						{#if data.summary.fields[st.key]}
							Range {data.summary.fields[st.key].min.toFixed(st.digits)}–{data.summary.fields[st.key].max.toFixed(st.digits)}{st.unit}
						{:else}
							No samples
						{/if}
					</div>
				</div>
			{/each}
		</div>

		{#if Object.keys(data.summary.predictions).length > 0}
			<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-4">
				<ConditionBar title="Time in each condition" counts={data.summary.predictions} />
			</div>
		{/if}

		<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-4 sm:p-5">
			<UPlotChart
				title="Gas score (SG, 0–100)"
				{timestamps}
				series={[{ label: 'SG', values: rows.map((r) => r.sg), color: '#3b72e0', width: 2 }]}
				height={240}
				yRange={[0, 100]}
				{conditions}
			/>
		</div>

		<div class="grid grid-cols-1 gap-4 lg:grid-cols-2">
			<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-4">
				<UPlotChart
					title="Temperature (°C)"
					{timestamps}
					series={[{ label: 'Temp', values: rows.map((r) => r.temperature), color: '#3b72e0' }]}
					height={200}
					unit=" °C"
					digits={1}
				/>
			</div>
			<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-4">
				<UPlotChart
					title="Humidity (%)"
					{timestamps}
					series={[{ label: 'RH', values: rows.map((r) => r.humidity), color: '#85858d' }]}
					height={200}
					unit=" %"
					digits={0}
				/>
			</div>
		</div>

		<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)]">
			<button
				type="button"
				onclick={() => (showTable = !showTable)}
				class="flex w-full cursor-pointer items-center justify-between px-4 py-3 text-left text-xs font-medium text-[var(--fg)]"
			>
				<span>Raw readings table (latest 200 rows)</span>
				<span class="text-[var(--muted)]">{showTable ? 'Hide' : 'Show'}</span>
			</button>

			{#if showTable}
				<div class="overflow-x-auto border-t border-[var(--border)]">
					<table class="w-full text-left text-xs">
						<thead class="bg-[var(--bg-subtle)] text-[var(--muted)]">
							<tr>
								<th class="px-3 py-2 font-medium">Time</th>
								<th class="px-3 py-2 font-medium">Source</th>
								<th class="px-3 py-2 font-medium">Temp</th>
								<th class="px-3 py-2 font-medium">RH</th>
								<th class="px-3 py-2 font-medium">MQ-2</th>
								<th class="px-3 py-2 font-medium">SG</th>
								<th class="px-3 py-2 font-medium">Class</th>
								<th class="px-3 py-2 font-medium">Conf</th>
							</tr>
						</thead>
						<tbody class="divide-y divide-[var(--border)] tabular">
							{#each rows.slice(-200).reverse() as r (r.id ?? r.ts)}
								<tr class="hover:bg-[var(--surface-2)]/50">
									<td class="whitespace-nowrap px-3 py-1.5 text-[var(--muted)]">
										{new Date(r.ts * 1000).toLocaleString('en-GB', { hour12: false })}
									</td>
									<td class="px-3 py-1.5">{r.source}</td>
									<td class="px-3 py-1.5">{r.temperature?.toFixed(1) ?? '–'}</td>
									<td class="px-3 py-1.5">{r.humidity != null ? Math.round(r.humidity) : '–'}</td>
									<td class="px-3 py-1.5">{r.mq2 != null ? Math.round(r.mq2) : '–'}</td>
									<td class="px-3 py-1.5">{r.sg != null ? r.sg.toFixed(1) : '–'}</td>
									<td class="px-3 py-1.5">{r.prediction ?? '–'}</td>
									<td class="px-3 py-1.5">{r.confidence != null ? `${Math.round(r.confidence * 100)}%` : '–'}</td>
								</tr>
							{/each}
						</tbody>
					</table>
				</div>
			{/if}
		</div>
	{/if}
</div>
