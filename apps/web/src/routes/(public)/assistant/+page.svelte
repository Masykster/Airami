<script lang="ts">
	import { ApiError } from '$lib/api';
	import Chat from '$lib/components/Chat.svelte';
	import { i18n } from '$lib/i18n/i18n.svelte';
	import { realtime } from '$lib/realtime.svelte';

	const t = $derived(i18n.t.assistant);
	const ready = $derived(Boolean(realtime.status?.ml_online && realtime.status?.llm_configured));

	function describeError(err: unknown): string {
		if (err instanceof ApiError && err.status === 429) return t.limit(i18n.duration(err.retryAfterS ?? 3600));
		if (err instanceof ApiError && err.status === 400) return t.tooLong;
		return t.failed;
	}
</script>

<svelte:head>
	<title>{t.title} — Airami</title>
</svelte:head>

<div class="flex flex-col gap-5">
	<div>
		<h1 class="text-2xl font-semibold tracking-tight sm:text-3xl">{t.title}</h1>
		<p class="mt-1 max-w-[60ch] text-[var(--muted)]">{t.intro}</p>
	</div>

	{#if realtime.status && !ready}
		<section class="card p-8 text-center">
			<h2 class="text-lg font-semibold">{t.off.title}</h2>
			<p class="mt-1 text-[var(--muted)]">{t.off.text}</p>
			<a href="/guide" class="btn btn-pill btn-primary mt-5 h-11 px-6 text-base">{t.off.action}</a>
		</section>
	{:else}
		<Chat text={t.chat} examples={t.examples} {ready} {describeError} />
		<p class="text-sm text-[var(--muted)]">{realtime.status ? t.caution : i18n.t.status.connecting}</p>
	{/if}
</div>
