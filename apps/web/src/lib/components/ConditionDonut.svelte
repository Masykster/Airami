<script lang="ts">
	import { formatPercent } from '$lib/format';
	import { conditionShares } from '$lib/insights';
	import { LABELS, LABEL_COLOR, type Label } from '$lib/types';
	import ConditionLegend from './ConditionLegend.svelte';

	/** Place inside an `@container`: the legend sits beside the ring when there is room. */
	let { counts }: { counts: Partial<Record<Label, number>> } = $props();

	const RADIUS = 46;
	const LENGTH = 2 * Math.PI * RADIUS;
	const STROKE = 12;
	const GAP = 6;

	const shares = $derived(conditionShares(counts));
	const dominant = $derived(shares && LABELS.reduce((a, b) => (shares[b] > shares[a] ? b : a)));

	const segments = $derived.by(() => {
		if (!shares) return [];
		const present = LABELS.filter((l) => shares[l] > 0);
		if (present.length === 1) return [{ label: present[0], dash: LENGTH, offset: 0 }];
		// Round caps extend each stroke by STROKE / 2 at both ends, so a segment needs at least
		// STROKE + GAP of arc to stay visible without touching its neighbours.
		const reserved = STROKE + GAP;
		const arcs = present.map((l) => Math.max(reserved + 0.1, shares[l] * LENGTH));
		const excess = arcs.reduce((a, b) => a + b, 0) - LENGTH;
		arcs[arcs.indexOf(Math.max(...arcs))] -= excess;
		let start = 0;
		return present.map((label, i) => {
			const segment = { label, dash: arcs[i] - reserved, offset: -(start + reserved / 2) };
			start += arcs[i];
			return segment;
		});
	});
</script>

<div class="mt-3 flex flex-col items-center gap-3 @min-[300px]:flex-row @min-[300px]:justify-center @min-[300px]:gap-7">
	<div class="relative h-[132px] w-[132px] shrink-0">
		<svg viewBox="0 0 120 120" class="h-full w-full -rotate-90" aria-hidden="true">
			{#if segments.length === 0}
				<circle cx="60" cy="60" r={RADIUS} fill="none" stroke="var(--line)" stroke-width={STROKE} />
			{/if}
			{#each segments as s (s.label)}
				<circle
					cx="60"
					cy="60"
					r={RADIUS}
					fill="none"
					stroke={LABEL_COLOR[s.label]}
					stroke-width={STROKE}
					stroke-linecap="round"
					stroke-dasharray="{s.dash} {LENGTH}"
					stroke-dashoffset={s.offset}
				/>
			{/each}
		</svg>
		<div class="absolute inset-0 grid place-content-center text-center">
			<span class="text-[22px] leading-tight font-semibold tracking-tight">
				{shares && dominant ? formatPercent(shares[dominant]) : '–'}
			</span>
			<span class="text-[10px] font-semibold tracking-wider text-[var(--muted)]">{dominant ?? 'NO DATA'}</span>
		</div>
	</div>
	<ConditionLegend
		{shares}
		class="justify-center @min-[300px]:flex-col @min-[300px]:gap-2.5 @min-[300px]:text-xs"
	/>
</div>
