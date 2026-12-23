<script lang="ts">
	import Icon, { type IconName } from './Icon.svelte';

	let {
		label,
		value,
		unit = '',
		detail = '',
		icon
	}: {
		label: string;
		value: string;
		unit?: string;
		detail?: string;
		icon?: IconName;
	} = $props();
</script>

<div class="card relative">
	{#if icon}
		<span
			class="absolute top-3.5 right-3.5 grid h-9 w-9 place-items-center rounded-full border border-[var(--knob-edge)] text-[var(--accent-text)] [background:var(--knob)]"
		>
			<Icon name={icon} class="h-[18px] w-[18px]" />
		</span>
	{/if}
	<div class="text-xs text-[var(--muted)] {icon ? 'pr-10' : ''}">{label}</div>
	<div class="mt-1 text-[26px] leading-tight font-medium tracking-tight tabular-nums">
		{value}{#if unit && value !== '–'}<span class="ml-0.5 text-sm font-normal tracking-normal text-[var(--muted)]">{unit}</span>{/if}
	</div>
	{#if detail}
		<div class="tabular mt-1 text-[11.5px] text-[var(--muted)]">{detail}</div>
	{/if}
</div>
