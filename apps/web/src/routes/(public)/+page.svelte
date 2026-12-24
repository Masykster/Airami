<script lang="ts">
	import { onMount } from 'svelte';
	import { goto } from '$app/navigation';
	import Icon, { type IconName } from '$lib/components/Icon.svelte';
	import StatusHero from '$lib/components/StatusHero.svelte';
	import StatusLegend from '$lib/components/StatusLegend.svelte';
	import { Demo } from '$lib/demo.svelte';
	import { i18n } from '$lib/i18n/i18n.svelte';
	import { isTauri } from '$lib/platform';
	import { view } from '$lib/public-view.svelte';

	const t = $derived(i18n.t);

	// The card shows the real status when there is one, otherwise a labelled example that plays by itself
	const example = new Demo();
	const live = $derived(view.source === 'device' && view.condition !== null);
	const shown = $derived((live && view.condition) || example.condition);

	const links: Array<{ href: string; icon: IconName; title: string; text: string }> = $derived([
		{ href: '/status', icon: 'home', title: t.nav.status, text: t.landing.links.status },
		{ href: '/history', icon: 'history', title: t.nav.history, text: t.landing.links.history },
		{ href: '/assistant', icon: 'chat', title: t.nav.assistant, text: t.landing.links.assistant },
		{ href: '/guide', icon: 'guide', title: t.nav.guide, text: t.landing.links.guide }
	]);

	onMount(() => {
		// Someone who installed the app already knows what Airami is
		if (isTauri()) {
			void goto('/status', { replaceState: true });
			return;
		}
		example.start();
		return () => example.stop();
	});
</script>

<svelte:head>
	<title>Airami — {t.landing.title}</title>
</svelte:head>

<div class="flex flex-col gap-16 sm:gap-20">
	<section class="grid items-center gap-10 lg:grid-cols-[minmax(0,1.05fr)_minmax(0,1fr)] lg:gap-12 lg:pt-6">
		<div>
			<h1 class="text-[2.25rem] leading-[1.1] font-semibold tracking-tight text-balance sm:text-5xl">{t.landing.title}</h1>
			<p class="mt-4 max-w-[52ch] text-lg text-[var(--muted)]">{t.landing.intro}</p>
			<div class="mt-7 flex flex-wrap gap-3 max-sm:*:w-full">
				<a href="/status" class="btn btn-pill btn-primary h-13 px-7 text-base">
					{t.landing.openStatus}
					<Icon name="arrow" class="h-[18px] w-[18px]" />
				</a>
				<a href="/status?demo" class="btn btn-pill h-13 px-7 text-base">{t.demo.start}</a>
			</div>
		</div>

		<figure>
			<StatusHero
				tone={shown}
				name={t.conditions[shown].name}
				title={t.conditions[shown].title}
				advice={t.conditions[shown].advice}
				badge={live ? undefined : t.demo.badge}
			/>
			{#if live}
				<figcaption class="mt-3 text-center text-sm text-[var(--muted)]">{t.status.title}, {t.place}</figcaption>
			{/if}
		</figure>
	</section>

	<section>
		<h2 class="mb-5 text-2xl font-semibold tracking-tight">{t.landing.meaning}</h2>
		<StatusLegend />
	</section>

	<section>
		<h2 class="mb-5 text-2xl font-semibold tracking-tight">{t.landing.how}</h2>
		<ol class="grid grid-cols-1 gap-x-10 gap-y-7 md:grid-cols-3">
			{#each t.landing.steps as step, i (step.title)}
				<li class="flex gap-4 md:flex-col md:gap-3">
					<span class="grid h-10 w-10 shrink-0 place-items-center rounded-full border border-[var(--knob-edge)] text-lg font-semibold text-[var(--accent-text)] [background:var(--knob)]">
						{i + 1}
					</span>
					<div>
						<h3 class="text-lg font-semibold">{step.title}</h3>
						<p class="mt-1 text-[var(--muted)]">{step.text}</p>
					</div>
				</li>
			{/each}
		</ol>
	</section>

	<section>
		<h2 class="mb-5 text-2xl font-semibold tracking-tight">{t.landing.explore}</h2>
		<ul class="grid grid-cols-1 gap-4 sm:grid-cols-2">
			{#each links as link (link.href)}
				<li>
					<a href={link.href} class="card group flex h-full items-center gap-4 p-5 transition-colors hover:bg-[var(--glass-hi)]">
						<Icon name={link.icon} class="h-6 w-6 text-[var(--accent-text)]" />
						<span class="min-w-0 flex-1">
							<span class="block text-lg font-semibold">{link.title}</span>
							<span class="block text-[var(--muted)]">{link.text}</span>
						</span>
						<Icon name="arrow" class="h-5 w-5 text-[var(--muted)] transition-transform group-hover:translate-x-1" />
					</a>
				</li>
			{/each}
		</ul>
	</section>

	<section class="border-t border-[var(--glass-border)] pt-8">
		<h2 class="text-lg font-semibold">{t.landing.limits}</h2>
		<ul class="mt-3 flex max-w-[70ch] list-disc flex-col gap-2 pl-5 text-[var(--muted)]">
			{#each t.landing.limitItems as item (item)}
				<li>{item}</li>
			{/each}
		</ul>
	</section>
</div>
