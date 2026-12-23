<script lang="ts">
	import { formatPercent } from '$lib/format';
	import { LABELS, LABEL_COLOR, type Label } from '$lib/types';

	let {
		shares,
		class: className = ''
	}: {
		/** Fraction per condition, or `null` when there is no data */
		shares: Record<Label, number> | null;
		class?: string;
	} = $props();
</script>

<ul class="flex flex-wrap gap-x-3.5 gap-y-1.5 text-[11.5px] text-[var(--muted)] {className}">
	{#each LABELS as label (label)}
		<li class="flex items-center gap-1.5">
			<span class="h-2 w-2 rounded-full" style="background-color: {LABEL_COLOR[label]}"></span>
			{label}
			<span class="tabular text-[var(--fg)]">{shares ? formatPercent(shares[label]) : '–'}</span>
		</li>
	{/each}
</ul>
