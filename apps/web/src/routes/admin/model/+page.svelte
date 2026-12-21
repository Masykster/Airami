<script lang="ts">
	import { onMount } from 'svelte';
	import { admin } from '$lib/admin.svelte';
	import { realtime } from '$lib/realtime.svelte';
	import {
		edgeModelDownloadUrl,
		exportEdgeModel,
		fetchModelInfo,
		generateSyntheticDataset,
		trainModels
	} from '$lib/api';
	import { handleDownloadClick } from '$lib/platform';
	import type { ModelResponse } from '$lib/types';
	import ConfusionMatrix from '$lib/components/ConfusionMatrix.svelte';

	let info = $state<ModelResponse | null>(null);
	let activeTab = $state<'classifier' | 'forecast'>('classifier');
	let trainChoice = $state<'real' | 'synthetic'>('real');
	let busy = $state<string | null>(null);
	let notice = $state<{ ok: boolean; text: string } | null>(null);

	const authPw = $derived(realtime.status?.control_locked ? admin.password : undefined);
	const clf = $derived(info?.metrics?.classifier ?? null);
	const fc = $derived(info?.metrics?.forecast ?? null);
	const selectedFile = $derived(
		trainChoice === 'real' ? info?.datasets?.real : info?.datasets?.synthetic
	);
	const sortedImportances = $derived(
		clf
			? Object.entries(clf.feature_importance).sort((a, b) => b[1] - a[1])
			: []
	);
	const maxImp = $derived(
		sortedImportances.length > 0 ? Math.max(...sortedImportances.map(([, v]) => v), 0.01) : 1
	);

	async function load() {
		try {
			info = await fetchModelInfo();
		} catch (err) {
			notice = { ok: false, text: err instanceof Error ? err.message : 'Failed to load model info' };
		}
	}

	onMount(() => {
		load();
	});

	async function genSynthetic() {
		busy = 'synthetic';
		notice = null;
		try {
			const res = await generateSyntheticDataset(authPw);
			notice = { ok: true, text: `Generated ${res.info.rows} synthetic rows across ${res.sessions} sessions.` };
			await load();
		} catch (err) {
			notice = { ok: false, text: err instanceof Error ? err.message : 'Generation failed' };
		} finally {
			busy = null;
		}
	}

	async function runTrain() {
		busy = 'train';
		notice = null;
		try {
			const res = await trainModels(trainChoice, authPw);
			const notes: string[] = [];
			if (res.classifier_error) notes.push(`Classifier: ${res.classifier_error}`);
			if (res.forecast_error) notes.push(`Forecast: ${res.forecast_error}`);
			if (notes.length > 0) {
				notice = { ok: true, text: `Training finished with notes — ${notes.join(' · ')}` };
			} else {
				notice = { ok: true, text: `Classifier and 5-minute forecast trained on ${trainChoice} dataset.` };
			}
			await load();
		} catch (err) {
			notice = { ok: false, text: err instanceof Error ? err.message : 'Training failed' };
		} finally {
			busy = null;
		}
	}

	async function writeEdge() {
		busy = 'export';
		notice = null;
		try {
			const res = await exportEdgeModel(authPw);
			notice = {
				ok: true,
				text: `Wrote edge_model.py (${(res.size_bytes / 1024).toFixed(1)} KiB, version ${res.version}).`
			};
		} catch (err) {
			notice = { ok: false, text: err instanceof Error ? err.message : 'Export failed' };
		} finally {
			busy = null;
		}
	}
</script>

<svelte:head>
	<title>Model — Airami</title>
</svelte:head>

<div class="flex flex-col gap-5">
	<div class="flex flex-wrap items-end justify-between gap-4">
		<div>
			<h1 class="text-2xl font-semibold tracking-tight text-[var(--fg)]">Model</h1>
			<p class="mt-1 max-w-[68ch] text-xs leading-relaxed text-[var(--muted)]">
				Random Forest classifier (AMAN / BERESIKO / BAHAYA) and 5-minute trend forecaster powered by the Python ML sidecar.
			</p>
		</div>

		{#if realtime.status?.control_locked}
			<label class="flex items-center gap-2 text-xs text-[var(--muted)]">
				<span>Admin password</span>
				<input
					type="password"
					value={admin.password}
					oninput={(e) => admin.set((e.currentTarget as HTMLInputElement).value)}
					placeholder="Control password"
					class="w-44 rounded-lg border border-[var(--border)] bg-[var(--surface)] px-2.5 py-1.5 text-xs text-[var(--fg)] outline-none focus:border-[var(--accent)]"
				/>
			</label>
		{/if}
	</div>

	{#if notice}
		<p
			class="rounded-lg border px-4 py-2.5 text-xs {notice.ok
				? 'border-[var(--led-aman)]/40 bg-[var(--led-aman)]/10 text-[var(--led-aman-text)]'
				: 'border-[var(--led-bahaya)]/40 bg-[var(--led-bahaya)]/10 text-[var(--led-bahaya-text)]'}"
		>
			{notice.text}
		</p>
	{/if}

	<section class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-5">
		<div class="flex flex-wrap items-center justify-between gap-3">
			<div class="inline-flex rounded-lg border border-[var(--border)] bg-[var(--bg-subtle)] p-0.5">
				<button
					type="button"
					onclick={() => (trainChoice = 'real')}
					class="cursor-pointer rounded-md px-3 py-1.5 text-xs font-medium transition {trainChoice === 'real'
						? 'bg-[var(--surface)] text-[var(--fg)]'
						: 'text-[var(--muted)] hover:text-[var(--fg)]'}"
				>
					Real ESP32 recordings
				</button>
				<button
					type="button"
					onclick={() => (trainChoice = 'synthetic')}
					class="cursor-pointer rounded-md px-3 py-1.5 text-xs font-medium transition {trainChoice === 'synthetic'
						? 'bg-[var(--surface)] text-[var(--fg)]'
						: 'text-[var(--muted)] hover:text-[var(--fg)]'}"
				>
					Synthetic (dev only)
				</button>
			</div>

			<div class="flex flex-wrap items-center gap-2">
				{#if trainChoice === 'synthetic'}
					<button
						type="button"
						disabled={busy !== null || !info?.ml_online}
						onclick={genSynthetic}
						class="cursor-pointer rounded-lg border border-[var(--border)] bg-[var(--surface-2)] px-3.5 py-2 text-xs font-medium text-[var(--fg)] transition hover:bg-[var(--border)] disabled:cursor-not-allowed disabled:opacity-45"
					>
						{busy === 'synthetic' ? 'Generating…' : 'Generate synthetic sessions'}
					</button>
				{/if}

				<button
					type="button"
					disabled={busy !== null || !info?.ml_online || !selectedFile?.exists}
					onclick={runTrain}
					class="cursor-pointer rounded-lg bg-[var(--accent)] px-4 py-2 text-xs font-medium text-white transition hover:bg-[var(--accent-hover)] active:scale-[0.98] disabled:cursor-not-allowed disabled:opacity-45"
				>
					{busy === 'train' ? 'Training…' : 'Train models'}
				</button>
			</div>
		</div>

		<p class="mt-3 text-xs text-[var(--muted)]">
			{#if !info?.ml_online}
				Python ML sidecar (<code class="tabular">services/ml</code>) is offline. Start it to train or export models.
			{:else if selectedFile?.exists}
				Selected file: <code class="tabular text-[var(--fg)]">{selectedFile.name}</code> ({selectedFile.rows} rows).
			{:else}
				No {trainChoice} dataset file found yet.
			{/if}
		</p>
	</section>

	<div class="inline-flex w-fit rounded-lg border border-[var(--border)] bg-[var(--surface)] p-0.5">
		<button
			type="button"
			onclick={() => (activeTab = 'classifier')}
			class="cursor-pointer rounded-md px-3.5 py-1.5 text-xs font-medium transition {activeTab === 'classifier'
				? 'bg-[var(--surface-2)] text-[var(--fg)]'
				: 'text-[var(--muted)] hover:text-[var(--fg)]'}"
		>
			Classifier
		</button>
		<button
			type="button"
			onclick={() => (activeTab = 'forecast')}
			class="cursor-pointer rounded-md px-3.5 py-1.5 text-xs font-medium transition {activeTab === 'forecast'
				? 'bg-[var(--surface-2)] text-[var(--fg)]'
				: 'text-[var(--muted)] hover:text-[var(--fg)]'}"
		>
			5-minute forecast
		</button>
	</div>

	{#if activeTab === 'classifier'}
		{#if !clf}
			<div class="rounded-[10px] border border-dashed border-[var(--border)] bg-[var(--surface)] p-8 text-center text-xs text-[var(--muted)]">
				No classifier trained yet.
			</div>
		{:else}
			{#if clf.synthetic}
				<div class="rounded-lg border border-[var(--led-bahaya)]/40 bg-[var(--led-bahaya)]/10 px-4 py-2.5 text-xs text-[var(--led-bahaya-text)]">
					Trained on <span class="font-semibold">synthetic</span> data. For development only — does not satisfy the real-data guideline.
				</div>
			{:else if clf.rows < (info?.min_rows ?? 150)}
				<div class="rounded-lg border border-[var(--led-beresiko)]/40 bg-[var(--led-beresiko)]/10 px-4 py-2.5 text-xs text-[var(--led-beresiko-text)]">
					Trained on {clf.rows} rows; the guideline requires at least {info?.min_rows ?? 150}.
				</div>
			{/if}

			<p class="tabular text-xs text-[var(--muted)]">
				Trained {new Date(clf.trained_at).toLocaleString('en-GB', { hour12: false })} from {clf.dataset}
				· {clf.rows} clean rows ({clf.train_rows} train / {clf.test_rows} test)
			</p>

			<div class="grid grid-cols-2 gap-4 lg:grid-cols-5">
				<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-4">
					<div class="text-xs text-[var(--muted)]">Accuracy</div>
					<div class="tabular mt-1 text-2xl font-medium text-[var(--fg)]">{(clf.accuracy * 100).toFixed(1)}%</div>
				</div>
				<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-4">
					<div class="text-xs text-[var(--muted)]">Precision</div>
					<div class="tabular mt-1 text-2xl font-medium text-[var(--fg)]">{(clf.precision_macro * 100).toFixed(1)}%</div>
				</div>
				<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-4">
					<div class="text-xs text-[var(--muted)]">Recall</div>
					<div class="tabular mt-1 text-2xl font-medium text-[var(--fg)]">{(clf.recall_macro * 100).toFixed(1)}%</div>
				</div>
				<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-4">
					<div class="text-xs text-[var(--muted)]">F1-score</div>
					<div class="tabular mt-1 text-2xl font-medium text-[var(--fg)]">{(clf.f1_macro * 100).toFixed(1)}%</div>
				</div>
				<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-4">
					<div class="text-xs text-[var(--muted)]">{clf.cv_folds}-fold CV</div>
					<div class="tabular mt-1 text-2xl font-medium text-[var(--fg)]">{(clf.cv_accuracy_mean * 100).toFixed(1)}%</div>
					<div class="tabular mt-0.5 text-[11px] text-[var(--muted)]">± {(clf.cv_accuracy_std * 100).toFixed(1)}%</div>
				</div>
			</div>

			<div class="grid grid-cols-1 gap-4 lg:grid-cols-2">
				<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-5">
					<ConfusionMatrix
						title="Confusion matrix (test set)"
						labels={clf.labels}
						matrix={clf.confusion_matrix}
					/>
				</div>

				<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-5">
					<h4 class="mb-4 text-xs font-medium tracking-wide text-[var(--muted)] uppercase">Feature importance</h4>
					<div class="flex flex-col gap-3">
						{#each sortedImportances as [feat, val] (feat)}
							<div class="flex items-center gap-3">
								<span class="tabular w-24 shrink-0 text-xs text-[var(--fg)]">{feat}</span>
								<div class="h-2.5 flex-1 overflow-hidden rounded-full bg-[var(--surface-2)]">
									<div
										class="h-full rounded-full bg-[var(--accent)]"
										style="width: {(val / maxImp) * 100}%"
									></div>
								</div>
								<span class="tabular w-12 shrink-0 text-right text-xs text-[var(--muted)]">
									{(val * 100).toFixed(1)}%
								</span>
							</div>
						{/each}
					</div>
				</div>
			</div>

			<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-5">
				<h3 class="mb-3 text-sm font-semibold text-[var(--fg)]">Per-class results</h3>
				<div class="overflow-x-auto">
					<table class="w-full text-left text-xs">
						<thead class="border-b border-[var(--border)] text-[var(--muted)]">
							<tr>
								<th class="py-2 pr-4 font-medium">Class</th>
								<th class="py-2 pr-4 font-medium">Precision</th>
								<th class="py-2 pr-4 font-medium">Recall</th>
								<th class="py-2 pr-4 font-medium">F1-score</th>
								<th class="py-2 font-medium">Support</th>
							</tr>
						</thead>
						<tbody class="divide-y divide-[var(--border)] tabular">
							{#each clf.labels as label (label)}
								<tr class="hover:bg-[var(--surface-2)]/40">
									<td class="py-2 pr-4 font-medium">{label}</td>
									<td class="py-2 pr-4">{((clf.per_class[label]?.precision ?? 0) * 100).toFixed(1)}%</td>
									<td class="py-2 pr-4">{((clf.per_class[label]?.recall ?? 0) * 100).toFixed(1)}%</td>
									<td class="py-2 pr-4">{((clf.per_class[label]?.['f1-score'] ?? 0) * 100).toFixed(1)}%</td>
									<td class="py-2">{Math.round(clf.per_class[label]?.support ?? 0)}</td>
								</tr>
							{/each}
						</tbody>
					</table>
				</div>
			</div>

			<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-5">
				<div class="flex flex-wrap items-center justify-between gap-3">
					<div>
						<h3 class="text-sm font-semibold text-[var(--fg)]">Deploy to ESP32</h3>
						<p class="mt-0.5 text-xs text-[var(--muted)]">
							Export compact <code class="tabular">edge_model.py</code> tables and upload precompiled <code class="tabular">.mpy</code> via <code class="tabular">tools/deploy</code>.
						</p>
					</div>
					<div class="flex items-center gap-2">
						<button
							type="button"
							disabled={busy !== null || !info?.ml_online}
							onclick={writeEdge}
							class="cursor-pointer rounded-lg border border-[var(--border)] bg-[var(--surface-2)] px-3.5 py-2 text-xs font-medium text-[var(--fg)] transition hover:bg-[var(--border)] disabled:opacity-45"
						>
							{busy === 'export' ? 'Writing…' : 'Write edge_model.py'}
						</button>
						<a
							href={edgeModelDownloadUrl()}
							download
							rel="external"
							onclick={(e) => handleDownloadClick(e, edgeModelDownloadUrl())}
							class="inline-flex items-center justify-center rounded-lg border border-[var(--border)] bg-[var(--surface)] px-3.5 py-2 text-xs font-medium text-[var(--fg)] transition hover:bg-[var(--surface-2)]"
						>
							Download edge_model.py
						</a>
					</div>
				</div>
			</div>

			<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-5">
				<h3 class="mb-3 text-sm font-semibold text-[var(--fg)]">Data cleaning</h3>
				<dl class="grid grid-cols-2 gap-3 text-xs sm:grid-cols-6">
					<div class="rounded-md bg-[var(--bg-subtle)] p-2.5">
						<dt class="text-[var(--muted)]">Rows in</dt>
						<dd class="tabular mt-0.5 text-sm font-medium">{clf.cleaning.rows_in}</dd>
					</div>
					<div class="rounded-md bg-[var(--bg-subtle)] p-2.5">
						<dt class="text-[var(--muted)]">Missing</dt>
						<dd class="tabular mt-0.5 text-sm font-medium">-{clf.cleaning.dropped_missing}</dd>
					</div>
					<div class="rounded-md bg-[var(--bg-subtle)] p-2.5">
						<dt class="text-[var(--muted)]">Bad label</dt>
						<dd class="tabular mt-0.5 text-sm font-medium">-{clf.cleaning.dropped_unknown_label}</dd>
					</div>
					<div class="rounded-md bg-[var(--bg-subtle)] p-2.5">
						<dt class="text-[var(--muted)]">Out of range</dt>
						<dd class="tabular mt-0.5 text-sm font-medium">-{clf.cleaning.dropped_out_of_range}</dd>
					</div>
					<div class="rounded-md bg-[var(--bg-subtle)] p-2.5">
						<dt class="text-[var(--muted)]">Duplicates</dt>
						<dd class="tabular mt-0.5 text-sm font-medium">-{clf.cleaning.dropped_duplicates}</dd>
					</div>
					<div class="rounded-md bg-[var(--bg-subtle)] p-2.5">
						<dt class="text-[var(--muted)]">Rows used</dt>
						<dd class="tabular mt-0.5 text-sm font-medium text-[var(--accent-text)]">{clf.cleaning.rows_out}</dd>
					</div>
				</dl>
			</div>
		{/if}
	{:else}
		{#if !fc}
			<div class="rounded-[10px] border border-dashed border-[var(--border)] bg-[var(--surface)] p-8 text-center text-xs text-[var(--muted)]">
				No forecast model trained yet. Needs at least 3 continuous sessions longer than 7 minutes.
			</div>
		{:else}
			{#if fc.synthetic}
				<div class="rounded-lg border border-[var(--led-bahaya)]/40 bg-[var(--led-bahaya)]/10 px-4 py-2.5 text-xs text-[var(--led-bahaya-text)]">
					Trained on <span class="font-semibold">synthetic</span> data (development only).
				</div>
			{/if}
			<p class="tabular text-xs text-[var(--muted)]">
				Trained {new Date(fc.trained_at).toLocaleString('en-GB', { hour12: false })} from {fc.dataset}
				· {fc.samples} samples from {fc.sessions} sessions ({fc.cv_folds}-fold grouped CV)
			</p>
			<div class="grid grid-cols-2 gap-4 lg:grid-cols-4">
				<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-4">
					<div class="text-xs text-[var(--muted)]">Class accuracy</div>
					<div class="tabular mt-1 text-2xl font-medium text-[var(--fg)]">{(fc.model.accuracy * 100).toFixed(1)}%</div>
					<div class="tabular mt-1 text-[11px] text-[var(--muted)]">
						{((fc.model.accuracy - fc.baseline.accuracy) * 100 >= 0 ? '+' : '')}{((fc.model.accuracy - fc.baseline.accuracy) * 100).toFixed(1)}% vs no trend
					</div>
				</div>
				<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-4">
					<div class="text-xs text-[var(--muted)]">Class F1-score</div>
					<div class="tabular mt-1 text-2xl font-medium text-[var(--fg)]">{(fc.model.f1_macro * 100).toFixed(1)}%</div>
					<div class="tabular mt-1 text-[11px] text-[var(--muted)]">
						{((fc.model.f1_macro - fc.baseline.f1_macro) * 100 >= 0 ? '+' : '')}{((fc.model.f1_macro - fc.baseline.f1_macro) * 100).toFixed(1)}% vs no trend
					</div>
				</div>
				<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-4">
					<div class="text-xs text-[var(--muted)]">Temperature MAE</div>
					<div class="tabular mt-1 text-2xl font-medium text-[var(--fg)]">
						{fc.mae.temperature.model.toFixed(2)} °C
					</div>
					<div class="tabular mt-1 text-[11px] text-[var(--muted)]">
						{fc.mae.temperature.model - fc.mae.temperature.persistence >= 0 ? '+' : ''}{(fc.mae.temperature.model - fc.mae.temperature.persistence).toFixed(2)} vs persistence
					</div>
				</div>
				<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-4">
					<div class="text-xs text-[var(--muted)]">Gas score MAE</div>
					<div class="tabular mt-1 text-2xl font-medium text-[var(--fg)]">
						{fc.mae.sg.model.toFixed(2)}
					</div>
					<div class="tabular mt-1 text-[11px] text-[var(--muted)]">
						{fc.mae.sg.model - fc.mae.sg.persistence >= 0 ? '+' : ''}{(fc.mae.sg.model - fc.mae.sg.persistence).toFixed(2)} vs persistence
					</div>
				</div>
			</div>

			<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-5">
				<ConfusionMatrix
					title="Class in 5 minutes (out-of-session CV)"
					labels={fc.labels}
					matrix={fc.confusion_matrix}
				/>
			</div>
		{/if}
	{/if}
</div>
