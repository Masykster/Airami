<script lang="ts">
	import { i18n } from '$lib/i18n/i18n.svelte';
	import Icon from './Icon.svelte';

	/** What to do about smoke: during a raised status, or as reference in the guide. */
	let { when }: { when: 'risk' | 'danger' | 'guide' } = $props();

	const t = $derived(i18n.t.actions);
	const causes = $derived([
		{ ...t.inside, icon: 'home' as const },
		{ ...t.outside, icon: 'vent' as const }
	]);
	const numbers = $derived([
		{ label: t.medical, number: '119' },
		{ label: t.fire, number: '113' },
		{ label: t.general, number: '112' }
	]);
</script>

<section class="flex flex-col gap-4">
	{#if when !== 'guide'}
		<h2 class="text-xl font-semibold tracking-tight">{t.title}</h2>
	{/if}

	{#if when === 'danger'}
		<p class="notice tone-bahaya flex items-start gap-3 p-4 text-base font-medium" role="alert">
			<Icon name="danger" class="mt-0.5 h-5 w-5" />
			{t.first}
		</p>
	{:else if when === 'guide'}
		<p>{t.firstInGuide}</p>
	{/if}

	<div class="grid grid-cols-1 gap-4 md:grid-cols-2">
		{#each causes as cause (cause.icon)}
			<div class="card p-5">
				<h3 class="flex items-center gap-2.5 text-base font-semibold">
					<Icon name={cause.icon} class="h-5 w-5 text-[var(--accent-text)]" />
					{cause.title}
				</h3>
				<p class="mt-0.5 text-sm text-[var(--muted)]">{cause.hint}</p>
				<ol class="mt-3 flex flex-col gap-2.5">
					{#each cause.steps as step, i (step)}
						<li class="flex gap-3">
							<span class="grid h-6 w-6 shrink-0 place-items-center rounded-full bg-[var(--glass-hi)] text-sm font-semibold">
								{i + 1}
							</span>
							{step}
						</li>
					{/each}
				</ol>
			</div>
		{/each}
	</div>

	{#if when !== 'risk'}
		<div class="card p-5">
			<ul class="grid grid-cols-1 gap-x-6 gap-y-3 sm:grid-cols-3">
				{#each numbers as { label, number } (number)}
					<li class="flex items-center justify-between gap-3 sm:flex-col sm:items-start">
						<span class="text-base">{label}</span>
						<a href="tel:{number}" class="btn btn-pill h-11 px-5 text-base font-semibold">
							<Icon name="phone" class="h-4 w-4" />
							{t.call(number)}
						</a>
					</li>
				{/each}
			</ul>
			<p class="mt-4 text-sm text-[var(--muted)]">{t.numbersNote}</p>
		</div>
	{/if}
</section>
