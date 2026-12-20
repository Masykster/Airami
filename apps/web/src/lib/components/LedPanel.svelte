<script lang="ts">
	import { LABELS, LABEL_COLOR, LABEL_TEXT_COLOR, type Label, type Probabilities } from '$lib/types';

	let {
		prediction = null,
		confidence = null,
		probabilities = null,
		inference = null,
		synthetic = false,
		compact = false
	}: {
		prediction: Label | null;
		confidence: number | null;
		probabilities: Probabilities | null;
		inference: 'edge' | 'dashboard' | null;
		synthetic?: boolean;
		compact?: boolean;
	} = $props();
</script>

<div class="flex h-full flex-col justify-between gap-4">
	{#if prediction}
		<div class="flex items-start justify-between gap-4">
			<div class="flex items-center gap-3.5">
				<span class="relative flex h-4 w-4 shrink-0 items-center justify-center">
					<span
						class="absolute inline-flex h-full w-full rounded-full opacity-35"
						style="background-color: {LABEL_COLOR[prediction]}"
					></span>
					<span
						class="relative inline-flex h-3 w-3 rounded-full"
						style="background-color: {LABEL_COLOR[prediction]}"
					></span>
				</span>
				<div>
					<div
						class="{compact ? 'text-xl' : 'text-2xl'} font-semibold tracking-tight leading-none"
						style="color: {LABEL_TEXT_COLOR[prediction]}"
					>
						{prediction}
					</div>
					<div class="mt-1.5 text-xs text-[var(--muted)]">
						{#if confidence !== null}
							<span class="tabular text-[var(--fg)]">{Math.round(confidence * 100)}%</span> confidence
						{/if}
						{#if inference}
							<span> · {inference === 'edge' ? 'classified on ESP32' : 'classified by ML sidecar'}</span>
						{/if}
					</div>
				</div>
			</div>
			{#if synthetic}
				<span
					class="shrink-0 rounded-md border border-[var(--border)] bg-[var(--surface-2)] px-2 py-0.5 text-[11px] font-medium text-[var(--muted)]"
				>
					Synthetic model
				</span>
			{/if}
		</div>

		{#if probabilities}
			<div class="flex flex-col gap-2.5">
				{#each LABELS as label (label)}
					<div class="flex items-center gap-3">
						<span class="w-16 shrink-0 text-[11px] font-medium text-[var(--muted)]">{label}</span>
						<div class="h-1.5 flex-1 overflow-hidden rounded-full bg-[var(--surface-2)]">
							<div
								class="h-full rounded-full transition-[width] duration-300"
								style="width: {Math.round((probabilities[label] ?? 0) * 100)}%; background-color: {LABEL_COLOR[label]}"
							></div>
						</div>
						<span class="tabular w-9 shrink-0 text-right text-[11px] text-[var(--fg)]">
							{Math.round((probabilities[label] ?? 0) * 100)}%
						</span>
					</div>
				{/each}
			</div>
		{/if}
	{:else}
		<div class="py-2">
			<div class="text-base font-medium text-[var(--fg)]">No prediction yet</div>
			<p class="mt-1 text-xs leading-relaxed text-[var(--muted)]">
				Start the simulator or connect the ESP32 to receive classifications. Edge predictions work even when the ML sidecar is offline.
			</p>
		</div>
	{/if}
</div>
