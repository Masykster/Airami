<script lang="ts">
	import { LABELS, LABEL_COLOR, type Probabilities } from '$lib/types';
	import ConditionLegend from './ConditionLegend.svelte';

	/** Place inside an `@container`: the legend sits beside the pie when there is room. */
	let { probabilities }: { probabilities: Probabilities } = $props();

	const R = 58;

	const slices = $derived.by(() => {
		const total = LABELS.reduce((sum, l) => sum + probabilities[l], 0) || 1;
		const top = LABELS.reduce((a, b) => (probabilities[b] > probabilities[a] ? b : a));
		let from = -Math.PI / 2;
		return LABELS.flatMap((label) => {
			const share = probabilities[label] / total;
			// An arc that closes on itself draws nothing, so a full slice becomes a circle
			if (share > 0.999) return [{ label, d: `M0,${-R}A${R},${R} 0 1 1 0,${R}A${R},${R} 0 1 1 0,${-R}Z` }];
			const to = from + share * Math.PI * 2;
			const middle = (from + to) / 2;
			const pull = label === top ? 5 : 2;
			const cx = Math.cos(middle) * pull;
			const cy = Math.sin(middle) * pull;
			const point = (angle: number) => `${cx + Math.cos(angle) * R},${cy + Math.sin(angle) * R}`;
			const d = `M${cx},${cy}L${point(from)}A${R},${R} 0 ${share > 0.5 ? 1 : 0} 1 ${point(to)}Z`;
			from = to;
			return share > 0.001 ? [{ label, d }] : [];
		});
	});
</script>

<div class="my-3 flex flex-col items-center gap-3 @min-[400px]:flex-row @min-[400px]:justify-center @min-[400px]:gap-8">
	<svg
		viewBox="-64 -64 128 128"
		class="w-full max-w-[170px] overflow-visible drop-shadow-[0_10px_18px_rgba(30,40,60,0.25)]"
		aria-hidden="true"
	>
		{#each slices as s (s.label)}
			<path d={s.d} fill={LABEL_COLOR[s.label]} stroke="var(--glass-border)" />
		{/each}
	</svg>
	<ConditionLegend
		shares={probabilities}
		class="justify-center @min-[400px]:flex-col @min-[400px]:gap-2.5 @min-[400px]:text-xs"
	/>
</div>
