<script lang="ts">
	let {
		title,
		labels,
		matrix
	}: {
		title: string;
		labels: string[];
		matrix: number[][];
	} = $props();

	const maxVal = $derived(
		Math.max(1, ...matrix.flat())
	);

	function cellOpacity(val: number): number {
		return 0.08 + (val / maxVal) * 0.78;
	}

	function isStrong(val: number): boolean {
		return val / maxVal >= 0.48;
	}
</script>

<div class="flex flex-col gap-3">
	<h4 class="text-xs font-medium tracking-wide text-[var(--muted)] uppercase">{title}</h4>
	<div class="overflow-x-auto">
		<div class="inline-grid min-w-[260px] gap-1.5" style="grid-template-columns: auto repeat({labels.length}, minmax(72px, 1fr))">
			<div></div>
			{#each labels as col (col)}
				<div class="pb-1 text-center text-[10px] font-medium tracking-wide text-[var(--muted)] uppercase">
					{col}
				</div>
			{/each}

			{#each labels as rowLabel, r (rowLabel)}
				<div class="flex items-center pr-2 text-[10px] font-medium tracking-wide text-[var(--muted)] uppercase">
					{rowLabel}
				</div>
				{#each labels as colLabel, c (colLabel)}
					<div
						class="tabular flex h-14 flex-col items-center justify-center rounded-md border border-[var(--border)] text-sm font-semibold"
						style="background-color: rgba(59, 114, 224, {cellOpacity(matrix[r]?.[c] ?? 0)}); color: {isStrong(matrix[r]?.[c] ?? 0) ? '#ffffff' : 'var(--fg)'}"
						title="Actual {rowLabel}, predicted {colLabel}: {matrix[r]?.[c] ?? 0}"
					>
						{matrix[r]?.[c] ?? 0}
					</div>
				{/each}
			{/each}
		</div>
	</div>
	<p class="text-[11px] text-[var(--muted)]">Rows: actual condition · Columns: predicted condition</p>
</div>
