<script lang="ts">
	import { page } from '$app/state';
	import Brand from '$lib/components/Brand.svelte';
	import { i18n } from '$lib/i18n/i18n.svelte';

	const t = $derived(i18n.t);
	const missing = $derived(page.status === 404);
</script>

<svelte:head>
	<title>{missing ? t.error.notFound : t.error.other} — Airami</title>
</svelte:head>

<main class="mx-auto flex min-h-dvh max-w-md flex-col items-center justify-center gap-6 px-6 py-10 text-center text-base">
	<Brand href="/" label={t.nav.home} />
	<div>
		<h1 class="text-2xl font-semibold tracking-tight">{missing ? t.error.notFound : t.error.other}</h1>
		<p class="mt-1.5 text-[var(--muted)]">{missing ? t.error.notFoundText : t.error.otherText}</p>
	</div>
	<a href="/status" class="btn btn-pill btn-primary h-12 px-6 text-base">{t.landing.openStatus}</a>
</main>
