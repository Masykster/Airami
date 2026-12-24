<script lang="ts" module>
	export interface ChatText {
		heading: string;
		placeholder: string;
		inputLabel: string;
		send: string;
		thinking: string;
		clear: string;
	}
</script>

<script lang="ts">
	import { tick } from 'svelte';
	import { askAssistant } from '$lib/api';
	import type { ChatMessage } from '$lib/types';

	let {
		text,
		examples,
		ready,
		describeError,
		oncontext
	}: {
		text: ChatText;
		examples: string[];
		/** False while the assistant cannot answer */
		ready: boolean;
		describeError: (err: unknown) => string;
		/** Receives the measurements the answer was based on */
		oncontext?: (context: string) => void;
	} = $props();

	const MAX_QUESTION = 600; // services/api rejects longer questions

	let messages = $state<ChatMessage[]>([]);
	let input = $state('');
	let busy = $state(false);
	let error = $state<string | null>(null);
	let log: HTMLDivElement | undefined = $state();

	async function send(question: string) {
		const content = question.trim();
		if (!content || busy || !ready) return;
		input = '';
		error = null;
		busy = true;
		const asked: ChatMessage[] = [...messages, { role: 'user', content }];
		messages = asked;
		await scrollToEnd();
		try {
			const res = await askAssistant(asked);
			oncontext?.(res.context);
			messages = [...asked, { role: 'assistant', content: res.answer }];
		} catch (err) {
			// Give the question back so it can be sent again
			messages = asked.slice(0, -1);
			input = content;
			error = describeError(err);
		} finally {
			busy = false;
			await scrollToEnd();
		}
	}

	async function scrollToEnd() {
		await tick();
		log?.lastElementChild?.scrollIntoView({ block: 'nearest', behavior: 'smooth' });
	}
</script>

<div class="card flex min-h-80 flex-col justify-between gap-4 sm:p-5">
	<div bind:this={log} class="flex flex-col gap-3" role="log" aria-live="polite">
		{#if messages.length === 0}
			<div class="py-6">
				<p class="text-base font-medium">{text.heading}</p>
				<div class="mt-3 flex flex-wrap gap-2">
					{#each examples as example (example)}
						<button
							type="button"
							disabled={!ready || busy}
							onclick={() => send(example)}
							class="btn h-auto min-h-10 py-2 text-left text-sm font-normal whitespace-normal"
						>
							{example}
						</button>
					{/each}
				</div>
			</div>
		{:else}
			{#each messages as message, i (i)}
				<div class="flex {message.role === 'user' ? 'justify-end' : 'justify-start'}">
					<div
						class="max-w-[85%] rounded-[18px] px-4 py-2.5 text-[15px] leading-relaxed whitespace-pre-wrap {message.role === 'user'
							? 'rounded-br-md text-white shadow-[var(--accent-glow)] [background:var(--accent-fill)]'
							: 'rounded-bl-md border border-[var(--glass-border)] bg-[var(--glass-hi)]'}"
					>
						{message.content}
					</div>
				</div>
			{/each}
			{#if busy}
				<p class="self-start rounded-[18px] rounded-bl-md border border-[var(--glass-border)] bg-[var(--glass-hi)] px-4 py-2.5 text-sm text-[var(--muted)]">
					{text.thinking}
				</p>
			{/if}
		{/if}
	</div>

	<div class="border-t border-[var(--line)] pt-3">
		{#if error}
			<p class="notice tone-bahaya mb-3 text-sm" role="alert">{error}</p>
		{/if}
		<form
			onsubmit={(e) => {
				e.preventDefault();
				send(input);
			}}
			class="flex gap-2"
		>
			<input
				type="text"
				bind:value={input}
				maxlength={MAX_QUESTION}
				disabled={!ready}
				readonly={busy}
				aria-label={text.inputLabel}
				placeholder={text.placeholder}
				class="field h-11 min-w-0 flex-1 rounded-full px-4 text-sm"
			/>
			<button type="submit" disabled={!ready || busy || !input.trim()} class="btn btn-pill btn-primary h-11 px-5 text-sm">
				{text.send}
			</button>
		</form>
		{#if messages.length > 0 && !busy}
			<button type="button" onclick={() => (messages = [])} class="mt-2 text-sm text-[var(--muted)] underline underline-offset-3 hover:text-[var(--fg)]">
				{text.clear}
			</button>
		{/if}
	</div>
</div>
