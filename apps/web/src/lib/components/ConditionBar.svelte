<script lang="ts">
	import { LABELS, LABEL_COLOR, type Label } from '$lib/types';

	let {
		title,
		counts
	}: {
		title: string;
		counts: Partial<Record<Label, number>>;
	} = $props();

	const total = $derived(LABELS.reduce((sum, l) => sum + (counts[l] ?? 0), 0));

	function countOf(label: Label): number {
		return counts[label] ?? 0;
	}

	function pctOf(label: Label): number {
		return total > 0 ? Math.round((countOf(label) / total) * 100) : 0;
	}
</script>

<div class="flex flex-col gap-2">
	<div class="flex flex-wrap items-center justify-between gap-2 text-xs">
		<span class="font-medium text-[var(--muted)]">{title}</span>
		<div class="flex items-center gap-3">
			{#each LABELS as label (label)}
				<span class="flex items-center gap-1.5 text-[var(--muted)]">
					<span class="h-2 w-2 rounded-full" style="background-color: {LABEL_COLOR[label]}"></span>
					<span>{label}</span>
					<span class="tabular text-[var(--fg)]">{pctOf(label)}%</span>
				</span>
			{/each}
		</div>
	</div>
	<div class="flex h-2 w-full overflow-hidden rounded-full bg-[var(--surface-2)]">
		{#if total > 0}
			{#each LABELS as label (label)}
				{#if countOf(label) > 0}
					<div
						class="h-full transition-[width] duration-300"
						style="width: {(countOf(label) / total) * 100}%; background-color: {LABEL_COLOR[label]}"
					></div>
				{/if}
			{/each}
		{/if}
	</div>
</div>
