<script module lang="ts">
	const circle = (cx: number, cy: number, r: number) =>
		`M${cx - r} ${cy}a${r} ${r} 0 1 0 ${2 * r} 0a${r} ${r} 0 1 0 ${-2 * r} 0z`;

	const PATHS = {
		home: ['m3 9 9-7 9 7v11a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z', 'M9 22V12h6v10'],
		live: ['M22 12h-4l-3 9L9 3l-3 9H2'],
		history: ['M3 3v18h18', 'm19 9-5 5-4-4-3 3'],
		chat: ['M21 15a2 2 0 0 1-2 2H7l-4 4V5a2 2 0 0 1 2-2h14a2 2 0 0 1 2 2z'],
		dataset: [
			'M3 5c0 1.66 4 3 9 3s9-1.34 9-3-4-3-9-3-9 1.34-9 3',
			'M3 5v14c0 1.66 4 3 9 3s9-1.34 9-3V5',
			'M3 12c0 1.66 4 3 9 3s9-1.34 9-3'
		],
		model: ['M9 9h6v6H9z', 'M5 5h14v14H5z', 'M9 2v3M15 2v3M9 19v3M15 19v3M2 9h3M2 15h3M19 9h3M19 15h3'],
		more: ['M3 3h7v7H3z', 'M14 3h7v7h-7z', 'M14 14h7v7h-7z', 'M3 14h7v7H3z'],
		sun: [
			circle(12, 12, 4),
			'M12 2v2M12 20v2M4.93 4.93l1.41 1.41M17.66 17.66l1.41 1.41M2 12h2M20 12h2M6.34 17.66l-1.41 1.41M19.07 4.93l-1.41 1.41'
		],
		moon: ['M21 12.79A9 9 0 1 1 11.21 3a7 7 0 0 0 9.79 9.79z'],
		settings: [
			circle(12, 12, 3),
			'M19.4 15a1.65 1.65 0 0 0 .33 1.82l.06.06a2 2 0 1 1-2.83 2.83l-.06-.06a1.65 1.65 0 0 0-1.82-.33 1.65 1.65 0 0 0-1 1.51V21a2 2 0 1 1-4 0v-.09A1.65 1.65 0 0 0 9 19.4a1.65 1.65 0 0 0-1.82.33l-.06.06a2 2 0 1 1-2.83-2.83l.06-.06a1.65 1.65 0 0 0 .33-1.82 1.65 1.65 0 0 0-1.51-1H3a2 2 0 1 1 0-4h.09A1.65 1.65 0 0 0 4.6 9a1.65 1.65 0 0 0-.33-1.82l-.06-.06a2 2 0 1 1 2.83-2.83l.06.06a1.65 1.65 0 0 0 1.82.33H9a1.65 1.65 0 0 0 1-1.51V3a2 2 0 1 1 4 0v.09a1.65 1.65 0 0 0 1 1.51 1.65 1.65 0 0 0 1.82-.33l.06-.06a2 2 0 1 1 2.83 2.83l-.06.06a1.65 1.65 0 0 0-.33 1.82V9c.26.6.77 1.02 1.51 1H21a2 2 0 1 1 0 4h-.09a1.65 1.65 0 0 0-1.51 1z'
		],
		download: ['M12 3v12', 'm7 10 5 5 5-5', 'M5 21h14'],
		chevron: ['m6 9 6 6 6-6'],
		check: ['M20 6 9 17l-5-5'],
		arrow: ['M5 12h14', 'm13 6 6 6-6 6'],
		wifi: [
			'M5 12.55a11 11 0 0 1 14.08 0',
			'M1.42 9a16 16 0 0 1 21.16 0',
			'M8.53 16.11a6 6 0 0 1 6.95 0',
			'M12 20h.01'
		],
		lock: ['M6 11h12a2 2 0 0 1 2 2v6a2 2 0 0 1-2 2H6a2 2 0 0 1-2-2v-6a2 2 0 0 1 2-2z', 'M8 11V7a4 4 0 0 1 8 0v4'],
		unlock: ['M6 11h12a2 2 0 0 1 2 2v6a2 2 0 0 1-2 2H6a2 2 0 0 1-2-2v-6a2 2 0 0 1 2-2z', 'M8 11V7a4 4 0 0 1 7.8-1.2'],
		temperature: ['M14 14.76V5a2 2 0 0 0-4 0v9.76a4 4 0 1 0 4 0z', 'M12 9v8'],
		humidity: ['M12 3s6.5 6.6 6.5 11.2a6.5 6.5 0 0 1-13 0C5.5 9.6 12 3 12 3z', 'M9 14.5a3 3 0 0 0 3 3'],
		gas: ['M7 15.5a4 4 0 0 1-.3-8 5.5 5.5 0 0 1 10.6 1.2 3.4 3.4 0 0 1-.3 6.8z', 'M8 19h8M11 22h5'],
		gauge: ['M4.5 18.5a9 9 0 1 1 15 0', 'm12.8 13 3.2-4', circle(12, 14, 1.3)]
	} satisfies Record<string, string[]>;

	export type IconName = keyof typeof PATHS;
</script>

<script lang="ts">
	let { name, class: className = 'h-5 w-5' }: { name: IconName; class?: string } = $props();
</script>

<svg
	class="shrink-0 {className}"
	viewBox="0 0 24 24"
	fill="none"
	stroke="currentColor"
	stroke-width="1.75"
	stroke-linecap="round"
	stroke-linejoin="round"
	aria-hidden="true"
>
	{#each PATHS[name] as d (d)}<path {d} />{/each}
</svg>
