<script lang="ts" module>
	import type { IconName } from './Icon.svelte';

	export interface TabItem {
		label: string;
		icon: IconName;
		active: boolean;
		/** A link, or a button that opens something */
		href?: string;
		onclick?: () => void;
		expanded?: boolean;
		controls?: string;
	}
</script>

<script lang="ts">
	import Icon from './Icon.svelte';

	let { items, label, class: className = '' }: { items: TabItem[]; label: string; class?: string } = $props();
</script>

<nav
	class="floating tabbar z-40 grid {className}"
	style="grid-template-columns: repeat({items.length}, minmax(0, 1fr))"
	aria-label={label}
>
	{#each items as item (item.icon)}
		{#if item.href}
			<a href={item.href} class={['tab', { active: item.active }]} aria-current={item.active ? 'page' : undefined}>
				<span class="knob"><Icon name={item.icon} /></span>
				{item.label}
			</a>
		{:else}
			<button
				type="button"
				class={['tab', { active: item.active }]}
				onclick={item.onclick}
				aria-expanded={item.expanded}
				aria-controls={item.controls}
			>
				<span class="knob"><Icon name={item.icon} /></span>
				{item.label}
			</button>
		{/if}
	{/each}
</nav>

<style>
	.tabbar {
		bottom: calc(12px + env(safe-area-inset-bottom));
		height: var(--tabbar-h);
		padding-inline: 10px;
		border: 1px solid var(--knob-edge);
		border-radius: 999px;
		background: var(--nav);
		-webkit-backdrop-filter: var(--nav-blur);
		backdrop-filter: var(--nav-blur);
		box-shadow: var(--nav-shadow);
	}
	.tab {
		display: flex;
		flex-direction: column;
		align-items: center;
		justify-content: center;
		gap: 2px;
		font-size: 12px;
		line-height: 1.2;
		font-weight: 500;
		color: var(--nav-text);
	}
	.knob {
		display: grid;
		place-items: center;
		width: 38px;
		height: 38px;
		border: 1px solid transparent;
		border-radius: 50%;
	}
	.tab.active {
		color: var(--accent-text);
	}
	.tab.active .knob {
		border-color: var(--knob-edge);
		background: var(--knob);
		box-shadow:
			0 6px 14px -6px rgba(20, 28, 40, 0.45),
			inset 0 1px 0 var(--knob-edge);
	}
	.tab:focus-visible {
		outline: none;
	}
	.tab:focus-visible .knob {
		outline: 2px solid var(--accent);
		outline-offset: 1px;
	}

	/* Solid fallback where blur is unavailable or less transparency is requested */
	@supports not ((backdrop-filter: blur(1px)) or (-webkit-backdrop-filter: blur(1px))) {
		.tabbar {
			background: var(--popup);
		}
	}
	@media (prefers-reduced-transparency: reduce) {
		.tabbar {
			background: var(--popup);
		}
	}
</style>
