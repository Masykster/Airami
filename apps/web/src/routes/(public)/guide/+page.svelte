<script lang="ts">
	import ActionSteps from '$lib/components/ActionSteps.svelte';
	import Icon from '$lib/components/Icon.svelte';
	import StatusLegend from '$lib/components/StatusLegend.svelte';
	import { i18n } from '$lib/i18n/i18n.svelte';

	const t = $derived(i18n.t.guide);
</script>

<svelte:head>
	<title>{t.title} — Airami</title>
</svelte:head>

<div class="flex flex-col gap-10">
	<div>
		<h1 class="text-2xl font-semibold tracking-tight sm:text-3xl">{t.title}</h1>
		<p class="mt-1 text-[var(--muted)]">{t.intro}</p>
	</div>

	<section>
		<h2 class="mb-4 text-xl font-semibold tracking-tight">{t.meaning}</h2>
		<StatusLegend />
	</section>

	<section>
		<h2 class="text-xl font-semibold tracking-tight">{t.smoke}</h2>
		<p class="mt-1 mb-4 text-[var(--muted)]">{t.smokeIntro}</p>
		<ActionSteps when="guide" />
	</section>

	<section>
		<h2 class="mb-4 text-xl font-semibold tracking-tight">{t.questions}</h2>
		<div class="card divide-y divide-[var(--line)] p-0">
			{#each t.faq as item (item.question)}
				<details class="group px-5">
					<summary class="flex cursor-pointer list-none items-center justify-between gap-4 py-4 font-medium [&::-webkit-details-marker]:hidden">
						{item.question}
						<Icon name="chevron" class="h-5 w-5 text-[var(--muted)] transition-transform group-open:rotate-180" />
					</summary>
					<p class="max-w-[68ch] pb-5 text-[var(--muted)]">{item.answer}</p>
				</details>
			{/each}
		</div>
	</section>

	<section class="text-sm text-[var(--muted)]">
		<h2 class="font-semibold text-[var(--fg)]">{t.sources}</h2>
		<ul class="mt-1.5 flex flex-col gap-1">
			{#each t.sourceLinks as source (source.href)}
				<li><a href={source.href} class="py-1 underline underline-offset-3 hover:text-[var(--fg)]">{source.label}</a></li>
			{/each}
		</ul>
	</section>
</div>
