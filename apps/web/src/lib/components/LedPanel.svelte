<script lang="ts">
	import { formatPercent } from '$lib/format';
	import { LABELS, LABEL_COLOR, LABEL_TEXT_COLOR, type Label, type Probabilities } from '$lib/types';

	let {
		prediction = null,
		confidence = null,
		probabilities = null,
		synthetic = false,
		facts = []
	}: {
		prediction: Label | null;
		confidence: number | null;
		probabilities: Probabilities | null;
		synthetic?: boolean;
		/** Short facts shown under the probabilities */
		facts?: Array<{ label: string; value: string | null }>;
	} = $props();
</script>

<div class="flex h-full flex-col justify-between gap-5">
	{#if prediction}
		<div class="flex items-start justify-between gap-4">
			<div class="flex items-center gap-3.5">
				<span
					class="h-3 w-3 shrink-0 rounded-full"
					style="background-color: {LABEL_COLOR[prediction]}; box-shadow: 0 0 0 3px color-mix(in srgb, {LABEL_COLOR[prediction]} 25%, transparent), 0 0 14px {LABEL_COLOR[prediction]}"
				></span>
				<div>
					<div class="text-[26px] leading-none font-semibold tracking-tight" style="color: {LABEL_TEXT_COLOR[prediction]}">
						{prediction}
					</div>
					{#if confidence !== null}
						<div class="mt-1.5 text-xs text-[var(--muted)]">
							<span class="tabular text-[var(--fg)]">{formatPercent(confidence)}</span> confidence
						</div>
					{/if}
				</div>
			</div>
			{#if synthetic}
				<span class="pill font-medium">Synthetic model</span>
			{/if}
		</div>

		{#if probabilities}
			<div class="flex flex-col gap-2.5">
				{#each LABELS as label (label)}
					<div class="flex items-center gap-3">
						<span class="w-16 shrink-0 text-[11.5px] font-medium text-[var(--muted)]">{label}</span>
						<div class="well h-2 flex-1 overflow-hidden rounded-full">
							<div
								class="h-full rounded-full transition-[width] duration-300"
								style="width: {(probabilities[label] ?? 0) * 100}%; background-color: {LABEL_COLOR[label]}"
							></div>
						</div>
						<span class="tabular w-9 shrink-0 text-right text-[11.5px]">{formatPercent(probabilities[label] ?? 0)}</span>
					</div>
				{/each}
			</div>
		{/if}

		{#if facts.length > 0}
			<dl class="grid grid-cols-3 gap-2">
				{#each facts as fact (fact.label)}
					<div class="well min-w-0 px-2.5 py-2 sm:px-3 sm:py-2.5">
						<dt class="text-[11.5px] text-[var(--muted)]">{fact.label}</dt>
						<dd class="mt-0.5 text-[13px] font-medium [overflow-wrap:anywhere]">{fact.value ?? '–'}</dd>
					</div>
				{/each}
			</dl>
		{/if}
	{:else}
		<div class="py-2">
			<div class="text-base font-medium">No prediction yet</div>
			<p class="mt-1 text-xs leading-relaxed text-[var(--muted)]">
				Start the simulator or connect the ESP32 to receive classifications. Edge predictions work even when the ML sidecar is offline.
			</p>
		</div>
	{/if}
</div>
