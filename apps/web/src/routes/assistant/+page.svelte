<script lang="ts">
	import { onMount } from 'svelte';
	import { admin } from '$lib/admin.svelte';
	import { realtime } from '$lib/realtime.svelte';
	import { askAssistant, fetchAssistantContext } from '$lib/api';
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
	<div class="flex flex-wrap items-end justify-between gap-4">
		<div>
			<h1 class="text-2xl font-semibold tracking-tight text-[var(--fg)]">AI assistant</h1>
			<p class="mt-1 max-w-[68ch] text-xs leading-relaxed text-[var(--muted)]">
				Grounded strictly in live readings, 30-minute history, and model predictions. Answers are advice, not a safety system.
			</p>
		</div>

		<div class="flex items-center gap-2">
			{#if realtime.status?.control_locked}
				<input
					type="password"
					value={admin.password}
					oninput={(e) => admin.set((e.currentTarget as HTMLInputElement).value)}
					placeholder="Control password"
					class="w-40 rounded-lg border border-[var(--border)] bg-[var(--surface)] px-2.5 py-1.5 text-xs text-[var(--fg)] outline-none focus:border-[var(--accent)]"
				/>
			{/if}
			{#if messages.length > 0}
				<button
					type="button"
					onclick={() => (messages = [])}
					class="cursor-pointer rounded-lg border border-[var(--border)] bg-[var(--surface)] px-3 py-1.5 text-xs font-medium text-[var(--muted)] hover:bg-[var(--surface-2)] hover:text-[var(--fg)]"
				>
					Clear chat
				</button>
			{/if}
		</div>
	</div>

	{#if !realtime.status?.ml_online}
		<div class="rounded-lg border border-[var(--border)] bg-[var(--surface)] px-4 py-3 text-xs text-[var(--muted)]">
			Python ML sidecar (<code class="tabular">services/ml</code>) is offline. Start it to enable the assistant.
		</div>
	{:else if !realtime.status?.llm_configured}
		<div class="rounded-lg border border-[var(--border)] bg-[var(--surface)] px-4 py-3 text-xs text-[var(--muted)]">
			Assistant is not configured. Set <code class="tabular">AIRAMI_LLM_BASE_URL</code> and <code class="tabular">AIRAMI_LLM_MODEL</code> (or <code class="tabular">[llm]</code> in <code class="tabular">airami-dashboard/.streamlit/secrets.toml</code>).
		</div>
	{/if}

	{#if context}
		<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)]">
			<button
				type="button"
				onclick={() => (showContext = !showContext)}
				class="flex w-full cursor-pointer items-center justify-between px-4 py-2.5 text-left text-xs font-medium text-[var(--muted)] hover:text-[var(--fg)]"
			>
				<span>Context sent to the model</span>
				<span>{showContext ? 'Hide' : 'Show'}</span>
			</button>
			{#if showContext}
				<pre class="tabular overflow-x-auto border-t border-[var(--border)] bg-[var(--bg-subtle)] p-4 text-[11px] leading-relaxed text-[var(--muted)]">{context}</pre>
			{/if}
		</div>
	{/if}

	{#if error}
		<p class="rounded-lg border border-[var(--led-bahaya)]/40 bg-[var(--led-bahaya)]/10 px-4 py-2.5 text-xs text-[var(--led-bahaya-text)]">
			{error}
		</p>
	{/if}

	<div class="flex min-h-[320px] flex-col justify-between gap-4 rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-4 sm:p-5">
		<div class="flex flex-col gap-3">
			{#if messages.length === 0}
				<div class="py-8">
					<p class="text-sm font-medium text-[var(--fg)]">Ask about the current air condition</p>
					<div class="mt-3 flex flex-wrap gap-2">
						{#each examples as ex (ex)}
							<button
								type="button"
								disabled={!llmReady || busy}
								onclick={() => send(ex)}
								class="cursor-pointer rounded-lg border border-[var(--border)] bg-[var(--bg-subtle)] px-3 py-1.5 text-left text-xs text-[var(--muted)] transition hover:bg-[var(--surface-2)] hover:text-[var(--fg)] disabled:cursor-not-allowed disabled:opacity-45"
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
							class="max-w-[85%] whitespace-pre-wrap rounded-xl px-4 py-2.5 text-sm leading-relaxed {msg.role === 'user'
								? 'bg-[var(--accent)] text-white'
								: 'border border-[var(--border)] bg-[var(--bg-subtle)] text-[var(--fg)]'}"
						>
							{msg.content}
						</div>
					</div>
				{/each}
				{#if busy}
					<div class="flex justify-start">
						<div class="rounded-xl border border-[var(--border)] bg-[var(--bg-subtle)] px-4 py-2.5 text-xs text-[var(--muted)]">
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
			class="flex gap-2 border-t border-[var(--border)] pt-3"
		>
			<input
				type="text"
				bind:value={input}
				disabled={!llmReady || busy}
				placeholder="Ask about the air quality…"
				class="flex-1 rounded-lg border border-[var(--border)] bg-[var(--bg)] px-3 py-2 text-sm text-[var(--fg)] outline-none focus:border-[var(--accent)] disabled:opacity-50"
			/>
			<button
				type="submit"
				disabled={!llmReady || busy || !input.trim()}
				class="cursor-pointer rounded-lg bg-[var(--accent)] px-4 py-2 text-xs font-medium text-white transition hover:bg-[var(--accent-hover)] active:scale-[0.98] disabled:cursor-not-allowed disabled:opacity-45"
			>
				Send
			</button>
		</form>
	</div>
</div>
