<script lang="ts" module>
	import type { Label } from '$lib/types';
	import type { IconName } from './Icon.svelte';

	export type StatusTone = Label | 'none';

	const ICONS: Record<Label, IconName> = { AMAN: 'safe', BERESIKO: 'risk', BAHAYA: 'danger' };
	const TONES: Record<StatusTone, string> = {
		AMAN: 'tone-aman',
		BERESIKO: 'tone-beresiko',
		BAHAYA: 'tone-bahaya',
		none: ''
	};
</script>

<script lang="ts">
	import type { Snippet } from 'svelte';
	import Icon from './Icon.svelte';

	let {
		tone,
		icon,
		name,
		title,
		advice,
		badge,
		children
	}: {
		tone: StatusTone;
		/** Defaults to the icon of the condition */
		icon?: IconName;
		name: string;
		title: string;
		advice: string;
		/** Marks data that is not the real status */
		badge?: string;
		children?: Snippet;
	} = $props();
</script>

<section class="card hero p-5 sm:p-7 {TONES[tone]}">
	{#if badge}
		<p class="mb-4 inline-flex h-7 items-center rounded-full bg-[var(--fg)] px-3 text-sm font-semibold text-[var(--popup)]">
			{badge}
		</p>
	{/if}
	<div class="flex items-center gap-4 sm:gap-6" role="status">
		<span class="emblem"><Icon name={icon ?? (tone === 'none' ? 'waiting' : ICONS[tone])} class="h-1/2 w-1/2" /></span>
		<div class="min-w-0">
			<p class="name text-[2.125rem] leading-[1.1] font-semibold tracking-tight sm:text-5xl">{name}</p>
			<p class="mt-1.5 text-base leading-snug font-medium sm:text-xl">{title}</p>
		</div>
	</div>
	<p class="mt-4 max-w-[60ch] text-base text-[var(--muted)] sm:mt-5 sm:text-lg">{advice}</p>
	{@render children?.()}
</section>

<style>
	.hero {
		--tint: var(--tone, transparent);
		border-radius: 1.75rem;
		background: linear-gradient(
			140deg,
			color-mix(in srgb, var(--tint) 26%, transparent) 0%,
			color-mix(in srgb, var(--tint) 7%, transparent) 70%
		), var(--glass);
		transition: background-color 0.3s;
	}
	.name {
		color: var(--tone-text, var(--fg));
	}
	.emblem {
		display: grid;
		flex-shrink: 0;
		place-items: center;
		width: 4.5rem;
		height: 4.5rem;
		border: 1px solid var(--knob-edge);
		border-radius: 50%;
		background: var(--knob);
		color: var(--tone-text, var(--muted));
	}
	/* Danger must stand out from the other two without relying on its hue */
	.tone-bahaya .emblem {
		border-color: transparent;
		background: var(--danger-fill);
		color: #fff;
	}
	@media (width >= 40rem) {
		.emblem {
			width: 6.5rem;
			height: 6.5rem;
		}
	}
</style>
