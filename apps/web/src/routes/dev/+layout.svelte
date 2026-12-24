<script lang="ts">
	import { onMount } from 'svelte';
	import { admin } from '$lib/admin.svelte';
	import DevShell from '$lib/components/DevShell.svelte';
	import PasswordGate from '$lib/components/PasswordGate.svelte';
	import { i18n } from '$lib/i18n/i18n.svelte';

	let { children } = $props();

	// The developer area is always in English, whatever language the public pages use
	onMount(() => {
		document.documentElement.lang = 'en';
		return () => (document.documentElement.lang = i18n.locale);
	});
</script>

<svelte:head>
	<title>Airami Dev</title>
	<meta name="robots" content="noindex" />
</svelte:head>

{#if admin.unlocked}
	<DevShell>{@render children()}</DevShell>
{:else}
	<main class="grid min-h-dvh place-items-center px-4 py-10">
		<PasswordGate />
	</main>
{/if}
