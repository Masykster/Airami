<script lang="ts">
	import { i18n } from '$lib/i18n/i18n.svelte';
	import { LABELS, type HistoryOverview, type Label } from '$lib/types';

	/** One row per day and one box per hour, coloured by the worst condition in that hour. */
	let { overview }: { overview: HistoryOverview } = $props();

	const HOURS = Array.from({ length: 24 }, (_, hour) => hour);
	const TICKS = [0, 6, 12, 18];

	type Cell = { hour: number; condition: Label | null; outside: boolean };

	const days = $derived.by(() => {
		const worst = new Map<number, Label>();
		for (const slot of overview.slots) {
			if (!slot.condition) continue;
			const hour = startOfHour(slot.ts);
			const known = worst.get(hour);
			if (!known || LABELS.indexOf(slot.condition) > LABELS.indexOf(known)) worst.set(hour, slot.condition);
		}

		const rows: Array<{ ts: number; cells: Cell[] }> = [];
		const day = new Date(overview.from * 1000);
		day.setHours(0, 0, 0, 0);
		while (day.getTime() / 1000 <= overview.to) {
			const cells = HOURS.map((hour) => {
				const start = new Date(day);
				start.setHours(hour);
				const ts = start.getTime() / 1000;
				return {
					hour,
					condition: worst.get(ts) ?? null,
					outside: ts > overview.to || ts + 3600 <= overview.from
				};
			});
			rows.push({ ts: day.getTime() / 1000, cells });
			day.setDate(day.getDate() + 1);
		}
		return rows.reverse(); // today first
	});

	const legend = $derived([
		...LABELS.map((label) => ({ label: i18n.t.conditions[label].name, kind: label.toLowerCase() })),
		{ label: i18n.t.history.noData, kind: 'empty' }
	]);

	function startOfHour(ts: number): number {
		const date = new Date(ts * 1000);
		date.setMinutes(0, 0, 0);
		return date.getTime() / 1000;
	}

	function describe(day: number, { hour, condition }: Cell): string {
		const state = condition ? i18n.t.conditions[condition].name : i18n.t.history.noData;
		return `${i18n.day(day)}, ${i18n.time(day + hour * 3600)}: ${state}`;
	}
</script>

<!-- The event list next to this map says the same in words -->
<div class="grid grid-cols-[auto_minmax(0,1fr)] items-center gap-x-3 gap-y-1.5" aria-hidden="true">
	{#each days as day (day.ts)}
		<span class="text-sm whitespace-nowrap text-[var(--muted)]">{i18n.day(day.ts, 'short')}</span>
		<div class="cells">
			{#each day.cells as cell (cell.hour)}
				<span
					class="cell {cell.outside ? 'outside' : (cell.condition?.toLowerCase() ?? 'empty')}"
					title={cell.outside ? undefined : describe(day.ts, cell)}
				></span>
			{/each}
		</div>
	{/each}
	<span></span>
	<div class="cells text-xs text-[var(--muted)]">
		{#each HOURS as hour (hour)}
			<span class="tick">{TICKS.includes(hour) ? String(hour).padStart(2, '0') : ''}</span>
		{/each}
	</div>
</div>

<ul class="mt-3 flex flex-wrap gap-x-5 gap-y-1.5 text-sm">
	{#each legend as item (item.kind)}
		<li class="flex items-center gap-2"><span class="cell key {item.kind}"></span>{item.label}</li>
	{/each}
</ul>

<style>
	.cells {
		display: grid;
		grid-template-columns: repeat(24, minmax(0, 1fr));
		gap: 2px;
	}
	.cell {
		height: 1.625rem;
		border-radius: 4px;
	}
	.key {
		width: 1rem;
		height: 1rem;
	}
	.tick {
		overflow: visible;
		white-space: nowrap;
	}
	.aman {
		background: color-mix(in srgb, var(--led-aman) 55%, transparent);
	}
	/* Texture as well as hue, so the levels can be told apart without colour vision */
	.beresiko {
		background: repeating-linear-gradient(
			45deg,
			var(--led-beresiko) 0 4px,
			color-mix(in srgb, var(--led-beresiko) 60%, #fff) 4px 6px
		);
	}
	.bahaya {
		background: var(--led-bahaya);
		box-shadow: inset 0 0 0 2px var(--led-bahaya-text);
	}
	.empty {
		border: 1px dashed color-mix(in srgb, var(--muted) 45%, transparent);
	}
	.outside {
		background: transparent;
	}
</style>
