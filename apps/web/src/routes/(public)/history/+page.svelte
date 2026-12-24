<script lang="ts">
	import { fetchHistoryOverview } from '$lib/api';
	import HourMap from '$lib/components/HourMap.svelte';
	import Segmented from '$lib/components/Segmented.svelte';
	import { i18n } from '$lib/i18n/i18n.svelte';
	import { LABEL_TONE, type HistoryOverview } from '$lib/types';

	type Range = '24h' | '7d';

	let range = $state<Range>('24h');
	let overview = $state<HistoryOverview | null>(null);
	let loading = $state(true);
	let failed = $state(false);
	let attempt = $state(0);

	const t = $derived(i18n.t);
	const ranges = $derived((['24h', '7d'] as const).map((key) => ({ key, label: t.history.ranges[key] })));

	$effect(() => {
		void attempt;
		let cancelled = false;
		loading = true;
		failed = false;
		fetchHistoryOverview(range, 'device')
			.then((res) => {
				if (!cancelled) overview = res;
			})
			.catch(() => {
				if (!cancelled) failed = true;
			})
			.finally(() => {
				if (!cancelled) loading = false;
			});
		return () => {
			cancelled = true;
		};
	});

	/** Share of the monitored time outside smoke events. Never rounds a real event away to 100%. */
	const clearShare = $derived.by(() => {
		if (!overview || overview.monitored_s === 0) return null;
		const smoky = overview.episodes.reduce((sum, e) => sum + e.end - e.start, 0);
		const share = Math.max(0, 1 - smoky / overview.monitored_s) * 100;
		return smoky > 0 ? Math.min(99.9, share) : 100;
	});
	const episodes = $derived(overview?.episodes.toReversed() ?? []);
	const averages = $derived([
		{ label: t.history.averageTemperature, value: overview?.summary.fields.temperature, format: (v: number) => `${i18n.number(v, 1)} °C` },
		{ label: t.history.averageHumidity, value: overview?.summary.fields.humidity, format: (v: number) => `${i18n.number(v)}%` }
	]);
</script>

<svelte:head>
	<title>{t.history.title} — Airami</title>
</svelte:head>

<div class="flex flex-col gap-5">
	<div class="flex flex-wrap items-end justify-between gap-x-4 gap-y-3">
		<div>
			<h1 class="text-2xl font-semibold tracking-tight sm:text-3xl">{t.history.title}</h1>
			<p class="mt-1 text-[var(--muted)]">{t.history.intro} {t.place}.</p>
		</div>
		<Segmented large label={t.history.range} options={ranges} value={range} onselect={(key) => (range = key)} />
	</div>

	{#if failed}
		<div class="notice tone-beresiko flex flex-wrap items-center justify-between gap-3 p-4 text-base" role="alert">
			{t.history.failed}
			<button type="button" onclick={() => (attempt += 1)} class="btn btn-pill h-10 px-5 text-sm">{t.retry}</button>
		</div>
	{:else if !overview}
		<p class="card p-8 text-center text-[var(--muted)]" role="status">{t.history.loading}</p>
	{:else if clearShare === null}
		<section class="card p-8 text-center">
			<h2 class="text-lg font-semibold">{t.history.empty.title}</h2>
			<p class="mt-1 text-[var(--muted)]">{t.history.empty.text}</p>
			<a href="/status" class="btn btn-pill btn-primary mt-5 h-11 px-6 text-base">{t.landing.openStatus}</a>
		</section>
	{:else}
		<!-- While another range loads, the previous one stays, dimmed -->
		<div class={['flex flex-col gap-5 transition-opacity', { 'opacity-60': loading }]} aria-busy={loading}>
			<section class="card flex flex-wrap items-center justify-between gap-x-10 gap-y-5 p-5 sm:p-7">
				<div>
					<p class="text-4xl font-semibold tracking-tight sm:text-5xl">
						{i18n.number(clearShare, clearShare === 100 ? 0 : 1)}%
						<span class="text-lg font-medium tracking-normal sm:text-2xl">{t.history.clear}</span>
					</p>
					<p class="mt-1.5 text-[var(--muted)]">
						{t.history.monitored(i18n.duration(overview.monitored_s))}
						{episodes.length === 0 ? t.history.noEpisodes : t.history.episodeCount(episodes.length)}
					</p>
				</div>
				<dl class="flex gap-8">
					{#each averages as average (average.label)}
						<div>
							<dt class="text-sm text-[var(--muted)]">{average.label}</dt>
							<dd class="mt-0.5 text-xl font-semibold tabular-nums">{average.value ? average.format(average.value.mean) : '–'}</dd>
						</div>
					{/each}
				</dl>
			</section>

			<section class="card p-5">
				<h2 class="text-lg font-semibold">{t.history.mapTitle}</h2>
				<p class="mt-0.5 mb-4 text-sm text-[var(--muted)]">{t.history.mapHint}</p>
				<HourMap {overview} />
			</section>

			<section class="card p-5">
				<h2 class="text-lg font-semibold">{t.history.episodes}</h2>
				<p class="mt-0.5 text-sm text-[var(--muted)]">{t.history.episodesHint}</p>
				{#if episodes.length === 0}
					<p class="mt-4">{t.history.noEpisodes}</p>
				{:else}
					<ul class="mt-2 divide-y divide-[var(--line)]">
						{#each episodes as episode (episode.start)}
							<li class="flex items-center justify-between gap-4 py-3.5">
								<div>
									<p class="font-medium">{i18n.day(episode.start)}, {i18n.time(episode.start)}</p>
									<p class="text-sm text-[var(--muted)]">
										{episode.ongoing ? t.history.ongoing : t.history.lasted(i18n.duration(episode.end - episode.start))}
									</p>
								</div>
								<span class="pill h-7 px-3 text-sm {LABEL_TONE[episode.condition]}">{t.conditions[episode.condition].name}</span>
							</li>
						{/each}
					</ul>
				{/if}
			</section>
		</div>
	{/if}
</div>
