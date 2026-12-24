<script lang="ts">
	import { onMount } from 'svelte';
	import ActionSteps from '$lib/components/ActionSteps.svelte';
	import Icon, { type IconName } from '$lib/components/Icon.svelte';
	import NotifyToggle from '$lib/components/NotifyToggle.svelte';
	import SmokeTrend from '$lib/components/SmokeTrend.svelte';
	import StatusHero from '$lib/components/StatusHero.svelte';
	import { demo } from '$lib/demo.svelte';
	import { i18n } from '$lib/i18n/i18n.svelte';
	import { agrees, bucketMeans, smokeLevel, ventState, type SmokeLevel } from '$lib/insights';
	import { view } from '$lib/public-view.svelte';
	import { realtime } from '$lib/realtime.svelte';
	import { LABELS, LABEL_COLOR, type Label } from '$lib/types';

	const t = $derived(i18n.t);
	const live = $derived(view.source !== 'offline' && view.source !== 'connecting');
	const raised = $derived(live && view.condition !== null && view.condition !== 'AMAN');

	const smoke: SmokeLevel | null = $derived(view.latest?.sg == null ? null : smokeLevel(view.latest.sg));
	const copy = $derived.by(() => {
		if (view.condition === null) return null;
		const condition = t.conditions[view.condition];
		return agrees(view.condition, smoke) ? condition : { ...condition, ...condition.mismatch };
	});

	const outlook = $derived.by(() => {
		const next = view.forecast?.label;
		if (!next || !view.condition) return t.status.forecast.none;
		const name = t.conditions[next].name;
		const change = LABELS.indexOf(next) - LABELS.indexOf(view.condition);
		if (change > 0) return t.status.forecast.worse(name);
		return change < 0 ? t.status.forecast.better(name) : t.status.forecast.same(name);
	});

	const readings: Array<{ label: string; icon: IconName; value: string }> = $derived([
		{
			label: t.status.temperature,
			icon: 'temperature',
			value: view.latest?.temperature == null ? '–' : `${i18n.number(view.latest.temperature, 1)} °C`
		},
		{
			label: t.status.humidity,
			icon: 'humidity',
			value: view.latest?.humidity == null ? '–' : `${i18n.number(view.latest.humidity)}%`
		},
		{ label: t.status.smoke, icon: 'gas', value: smoke ? t.status.smokeLevels[smoke] : '–' }
	]);

	const device = $derived.by(() => {
		const items: Array<{ icon: IconName; state: string; reason: string }> = [];
		const vent = ventState(view.latest?.vent);
		if (vent) items.push({ icon: 'vent', ...t.status.device.vent[vent] });
		if (view.latest?.fan != null) items.push({ icon: 'fan', ...t.status.device.fan[view.latest.fan ? 'on' : 'off'] });
		return items;
	});
	/** The usual reasons only hold while the device decides for itself. */
	const manual = $derived(view.latest?.mode === 'MANUAL');

	const synthetic = $derived(view.source !== 'demo' && Boolean(realtime.metrics?.classifier?.synthetic));

	onMount(() => {
		if (new URLSearchParams(location.search).has('demo')) demo.start();
		return () => demo.stop();
	});

	$effect(() => {
		if (view.source === 'offline') view.loadLastDeviceReading();
	});
</script>

<svelte:head>
	<title>{t.status.title} — Airami</title>
</svelte:head>

<div class="flex flex-col gap-5">
	<div class="flex flex-wrap items-baseline justify-between gap-x-4 gap-y-1">
		<h1 class="text-2xl font-semibold tracking-tight sm:text-3xl">{t.status.title}</h1>
		<p class="text-[var(--muted)]">
			{t.place}{#if view.source === 'device' || view.source === 'simulation'}, {t.status.updated(i18n.ago(view.age ?? 0)).toLowerCase()}{/if}
		</p>
	</div>

	{#if view.source === 'demo'}
		<div class="notice tone-accent flex flex-wrap items-center justify-between gap-x-5 gap-y-3 p-4 text-base">
			<p class="font-medium">{t.demo.banner}</p>
			<div class="flex flex-wrap items-center gap-2" role="group" aria-label={t.demo.choose}>
				{#each LABELS as label (label)}
					<button
						type="button"
						aria-pressed={demo.condition === label}
						onclick={() => demo.show(label)}
						class="btn btn-pill h-10 px-4 text-sm {demo.condition === label ? 'shadow-[inset_0_0_0_2px_currentColor]' : ''}"
					>
						<span class="h-2.5 w-2.5 rounded-full" style="background-color: {LABEL_COLOR[label]}"></span>
						{t.conditions[label].name}
					</button>
				{/each}
				<button type="button" onclick={() => demo.stop()} class="h-10 px-2 text-sm font-medium underline underline-offset-3">
					{t.demo.stop}
				</button>
			</div>
		</div>
	{:else if view.source === 'simulation'}
		<p class="notice tone-accent p-4 text-base font-medium">{t.simulation.banner}</p>
	{/if}

	{#if view.source === 'connecting'}
		<StatusHero tone="none" name="…" title={t.status.connecting} advice={t.status.connectingHint} />
	{:else if view.source === 'offline'}
		<StatusHero
			tone="none"
			icon="offline"
			name={t.status.offline.name}
			title={t.status.offline.title}
			advice={view.age === null ? t.status.offline.never : t.status.offline.since(i18n.ago(view.age))}
		>
			<p class="mt-1 max-w-[60ch] text-base text-[var(--muted)] sm:text-lg">
				{#if view.condition}{t.status.offline.last(t.conditions[view.condition].name)}.{/if}
				{t.status.offline.advice}
			</p>
			<button type="button" onclick={() => demo.start()} class="btn btn-pill btn-primary mt-5 h-12 px-6 text-base">
				<Icon name="play" class="h-[18px] w-[18px]" />
				{t.demo.start}
			</button>
		</StatusHero>
	{:else}
		<StatusHero
			tone={view.condition ?? 'none'}
			name={copy?.name ?? t.status.unknown.name}
			title={copy?.title ?? t.status.unknown.title}
			advice={copy?.advice ?? t.status.unknown.advice}
			badge={view.source === 'demo' ? t.demo.badge : view.source === 'simulation' ? t.simulation.badge : undefined}
		>
			<!-- In danger the answer is to leave; "likely to improve" must not invite anyone to stay -->
			{#if view.condition !== 'BAHAYA'}
				<dl class="mt-5 flex flex-wrap items-baseline gap-x-3 gap-y-0.5 border-t border-[var(--line)] pt-4">
					<dt class="text-[var(--muted)]">{t.status.forecast.title}</dt>
					<dd class="text-lg font-semibold">{outlook}</dd>
				</dl>
			{/if}
		</StatusHero>
	{/if}

	{#if raised}
		<ActionSteps when={view.condition === 'BAHAYA' ? 'danger' : 'risk'} />
	{/if}

	{#if live}
		<div class="grid grid-cols-1 gap-5 md:grid-cols-2">
			<section class="card p-5">
				<h2 class="text-lg font-semibold">{t.status.readings}</h2>
				<dl class="mt-2 divide-y divide-[var(--line)]">
					{#each readings as reading (reading.icon)}
						<div class="flex items-center gap-3 py-3">
							<Icon name={reading.icon} class="h-5 w-5 text-[var(--accent-text)]" />
							<dt>{reading.label}</dt>
							<dd class="ml-auto text-xl font-semibold tabular-nums">{reading.value}</dd>
						</div>
					{/each}
				</dl>
			</section>

			<section class="card p-5">
				<h2 class="text-lg font-semibold">{t.status.trend}</h2>
				<div class="mt-4">
					<SmokeTrend points={bucketMeans(view.recent, 'sg', 30)} />
				</div>
			</section>

			{#if device.length > 0}
				<section class="card p-5">
					<h2 class="text-lg font-semibold">{t.status.device.title}</h2>
					{#if manual}
						<p class="mt-0.5 text-sm text-[var(--muted)]">{t.status.device.manual}</p>
					{/if}
					<ul class="mt-3 flex flex-col gap-4">
						{#each device as item (item.icon)}
							<li class="flex gap-3">
								<Icon name={item.icon} class="mt-0.5 h-5 w-5 text-[var(--accent-text)]" />
								<div>
									<p class="font-medium">{item.state}</p>
									{#if !manual}
										<p class="text-sm text-[var(--muted)]">{item.reason}</p>
									{/if}
								</div>
							</li>
						{/each}
					</ul>
				</section>
			{/if}

			<NotifyToggle />
		</div>
	{/if}

	{#if synthetic && live}
		<p class="notice tone-beresiko p-4 text-base">{t.status.synthetic}</p>
	{/if}

	<div class="flex flex-col gap-1 text-sm text-[var(--muted)]">
		<p>{t.placeNote}</p>
		<p>{t.disclaimer}</p>
		<a href="/guide" class="mt-1 w-fit py-1 font-medium text-[var(--accent-text)] underline underline-offset-3">
			{t.status.whatIsThis}
		</a>
	</div>
</div>
