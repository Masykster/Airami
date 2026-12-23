<script lang="ts">
	import { conditionShares } from '$lib/insights';
	import { LABELS, LABEL_COLOR, type Label } from '$lib/types';
	import ConditionLegend from './ConditionLegend.svelte';

	let {
		title,
		counts
	}: {
		title: string;
		counts: Partial<Record<Label, number>>;
	} = $props();

	const shares = $derived(conditionShares(counts));
</script>

<div class="flex flex-col gap-2.5">
	<div class="flex flex-wrap items-center justify-between gap-2">
		<span class="text-xs font-medium text-[var(--muted)]">{title}</span>
		<ConditionLegend {shares} />
	</div>
	<div class="flex h-2.5 w-full gap-[3px]">
		{#if shares}
			{#each LABELS as label (label)}
				{#if shares[label] > 0}
					<div
						class="h-full min-w-2.5 rounded-full transition-[width] duration-300"
						style="width: {shares[label] * 100}%; background-color: {LABEL_COLOR[label]}"
					></div>
				{/if}
			{/each}
		{:else}
			<div class="well h-full w-full"></div>
		{/if}
	</div>
</div>
