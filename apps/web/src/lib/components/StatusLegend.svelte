<script lang="ts">
	import { i18n } from '$lib/i18n/i18n.svelte';
	import { LABELS, LABEL_TONE, type Label } from '$lib/types';
	import Icon, { type IconName } from './Icon.svelte';

	const ICONS: Record<Label, IconName> = { AMAN: 'safe', BERESIKO: 'risk', BAHAYA: 'danger' };
</script>

<ul class="grid grid-cols-1 gap-4 md:grid-cols-3">
	{#each LABELS as label (label)}
		<li class="card flex gap-4 p-5 md:flex-col md:gap-3 {LABEL_TONE[label]}">
			<Icon name={ICONS[label]} class="h-8 w-8 text-[var(--tone-text)]" />
			<div>
				<h3 class="text-xl font-semibold text-[var(--tone-text)]">{i18n.t.conditions[label].name}</h3>
				<p class="mt-0.5 font-medium">{i18n.t.conditions[label].title}</p>
				<p class="mt-0.5 text-[var(--muted)]">{i18n.t.conditions[label].advice}</p>
			</div>
		</li>
	{/each}
</ul>
