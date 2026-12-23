<script lang="ts">
	import { onMount } from 'svelte';
	import { admin } from '$lib/admin.svelte';
	import { realtime } from '$lib/realtime.svelte';
	import { askAssistant, fetchAssistantContext } from '$lib/api';
	import PasswordField from '$lib/components/PasswordField.svelte';
	import type { ChatMessage } from '$lib/types';

	let messages = $state<ChatMessage[]>([]);
	let input = $state('');
	let context = $state<string | null>(null);
	let showContext = $state(false);
	let busy = $state(false);
	let error = $state<string | null>(null);

	const authPw = $derived(realtime.status?.control_locked ? admin.password : undefined);
	const llmReady = $derived(Boolean(realtime.status?.ml_online && realtime.status?.llm_configured));

	const examples = [
		'Why is the room classified this way right now?',
		'What is the temperature and 5-minute forecast?',
		'What should I do if smoke rises to BERESIKO?'
	];

	async function loadContext() {
		if (!realtime.status?.ml_online || !realtime.status?.llm_configured) return;
		try {
			const res = await fetchAssistantContext();
			context = res.context;
		} catch {
			// Context preview is optional
		}
	}

	onMount(() => {
		loadContext();
	});

	async function send(text?: string) {
		const content = (text ?? input).trim();
		if (!content || busy) return;
		input = '';
		error = null;
		const next: ChatMessage[] = [...messages, { role: 'user', content }];
		messages = next;
		busy = true;
		try {
			const res = await askAssistant(next, authPw);
			context = res.context;
			messages = [...next, { role: 'assistant', content: res.answer }];
		} catch (err) {
			messages = next.slice(0, -1);
			error = err instanceof Error ? err.message : 'Assistant unavailable';
		} finally {
			busy = false;
		}
	}
</script>

<svelte:head>
	<title>AI Assistant — Airami</title>
</svelte:head>

<div class="flex flex-col gap-5">
	<div class="flex flex-wrap items-end justify-between gap-x-4 gap-y-3">
		<div>
			<h1 class="page-title">AI assistant</h1>
			<p class="mt-1 max-w-[68ch] text-xs leading-relaxed text-[var(--muted)]">
				Grounded strictly in live readings, 30-minute history, and model predictions. Answers are advice, not a safety system.
			</p>
		</div>

		<div class="flex items-center gap-2 max-sm:w-full">
			{#if realtime.status?.control_locked}
				<PasswordField label="Password" />
			{/if}
			{#if messages.length > 0}
				<button type="button" onclick={() => (messages = [])} class="btn">Clear chat</button>
			{/if}
		</div>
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

	{#if error}
		<p class="notice tone-bahaya" role="alert">{error}</p>
	{/if}

	<div class="card flex min-h-80 flex-col justify-between gap-4 sm:p-5">
		<div class="flex flex-col gap-3">
			{#if messages.length === 0}
				<div class="py-8">
					<p class="text-sm font-medium">Ask about the current air condition</p>
					<div class="mt-3 flex flex-wrap gap-2">
						{#each examples as ex (ex)}
							<button
								type="button"
								disabled={!llmReady || busy}
								onclick={() => send(ex)}
								class="btn h-auto py-2 text-left font-normal whitespace-normal"
							>
								{ex}
							</button>
						{/each}
					</div>
				</div>
			{:else}
				{#each messages as msg, i (i)}
					<div class="flex {msg.role === 'user' ? 'justify-end' : 'justify-start'}">
						<div
							class="max-w-[85%] rounded-[18px] px-4 py-2.5 text-sm leading-relaxed whitespace-pre-wrap {msg.role === 'user'
								? 'rounded-br-md text-white shadow-[var(--accent-glow)] [background:var(--accent-fill)]'
								: 'rounded-bl-md border border-[var(--glass-border)] bg-[var(--glass-hi)]'}"
						>
							{msg.content}
						</div>
					</div>
				{/each}
				{#if busy}
					<div class="flex justify-start">
						<div class="rounded-[18px] rounded-bl-md border border-[var(--glass-border)] bg-[var(--glass-hi)] px-4 py-2.5 text-xs text-[var(--muted)]">
							Thinking…
						</div>
					</div>
				{/if}
			{/if}
		</div>

		<form
			onsubmit={(e) => {
				e.preventDefault();
				send();
			}}
			class="flex gap-2 border-t border-[var(--line)] pt-3"
		>
			<input
				type="text"
				bind:value={input}
				disabled={!llmReady || busy}
				aria-label="Question about the air quality"
				placeholder="Ask about the air quality…"
				class="field h-10 min-w-0 flex-1 rounded-full px-4 text-sm"
			/>
			<button
				type="submit"
				disabled={!llmReady || busy || !input.trim()}
				class="btn btn-pill btn-primary h-10 px-5"
			>
				Send
			</button>
		</form>
	</div>
</div>
