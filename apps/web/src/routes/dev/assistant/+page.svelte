<script lang="ts">
	import { fetchAssistantContext } from '$lib/api';
	import Chat from '$lib/components/Chat.svelte';
	import { realtime } from '$lib/realtime.svelte';

	let context = $state<string | null>(null);
	let showContext = $state(false);

	const llmReady = $derived(Boolean(realtime.status?.ml_online && realtime.status?.llm_configured));

	const TEXT = {
		heading: 'Ask about the current air condition',
		placeholder: 'Ask about the air quality…',
		inputLabel: 'Question about the air quality',
		send: 'Send',
		thinking: 'Thinking…',
		clear: 'Clear chat'
	};
	const EXAMPLES = [
		'Why is the room classified this way right now?',
		'What is the temperature and 5-minute forecast?',
		'What should I do if smoke rises to BERESIKO?'
	];

	$effect(() => {
		if (!llmReady) return;
		fetchAssistantContext()
			.then((res) => (context = res.context))
			.catch(() => {}); // the preview is optional
	});
</script>

<svelte:head>
	<title>Assistant — Airami Dev</title>
</svelte:head>

<div class="flex flex-col gap-5">
	<div>
		<h1 class="page-title">AI assistant</h1>
		<p class="mt-1 max-w-[68ch] text-xs leading-relaxed text-[var(--muted)]">
			Grounded strictly in live readings, 30-minute history, and model predictions. Visitors get the same assistant with a limit; here the control password lifts it.
		</p>
	</div>

	{#if !realtime.status?.ml_online}
		<p class="notice">
			Python ML sidecar (<code class="tabular">services/ml</code>) is offline. Start it to enable the assistant.
		</p>
	{:else if !realtime.status?.llm_configured}
		<p class="notice">
			Assistant is not configured. Set <code class="tabular">AIRAMI_LLM_BASE_URL</code> and <code class="tabular">AIRAMI_LLM_MODEL</code> (or <code class="tabular">[llm]</code> in <code class="tabular">airami-dashboard/.streamlit/secrets.toml</code>).
		</p>
	{/if}

	{#if context}
		<div class="card overflow-hidden p-0">
			<button
				type="button"
				onclick={() => (showContext = !showContext)}
				aria-expanded={showContext}
				class="flex w-full items-center justify-between px-4 py-3.5 text-left text-xs font-medium text-[var(--muted)] hover:text-[var(--fg)]"
			>
				<span>Context sent to the model</span>
				<span>{showContext ? 'Hide' : 'Show'}</span>
			</button>
			{#if showContext}
				<pre class="tabular overflow-x-auto border-t border-[var(--line)] bg-[var(--well)] p-4 text-[11.5px] leading-relaxed text-[var(--muted)]">{context}</pre>
			{/if}
		</div>
	{/if}

	<Chat
		text={TEXT}
		examples={EXAMPLES}
		ready={llmReady}
		describeError={(err) => (err instanceof Error ? err.message : 'Assistant unavailable')}
		oncontext={(latest) => (context = latest)}
	/>
</div>
