<script lang="ts">
	import '../app.css';
	import { onDestroy, onMount } from 'svelte';
	import { i18n } from '$lib/i18n/i18n.svelte';
	import { isTauri } from '$lib/platform';
	import { realtime } from '$lib/realtime.svelte';
	import { theme } from '$lib/theme.svelte';

	let { children } = $props();

	onMount(() => {
		theme.init();
		i18n.init();
		realtime.start();
		if (!isTauri() && 'serviceWorker' in navigator) {
			navigator.serviceWorker.register('/sw.js').catch(() => {});
		}
	});

	onDestroy(() => realtime.stop());
</script>

<svelte:head>
	<title>Airami</title>
</svelte:head>

{@render children()}
