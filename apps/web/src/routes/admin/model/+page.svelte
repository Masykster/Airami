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
	import ConfusionMatrix from '$lib/components/ConfusionMatrix.svelte';
	import PasswordField from '$lib/components/PasswordField.svelte';
	import Segmented from '$lib/components/Segmented.svelte';
	import StatCard from '$lib/components/StatCard.svelte';
	import { formatDateTime, formatPercent } from '$lib/format';
	import { handleDownloadClick } from '$lib/platform';
	import type { ModelResponse } from '$lib/types';

	type Tab = 'classifier' | 'forecast';
	type TrainSource = 'real' | 'synthetic';

	const TABS: Array<{ key: Tab; label: string }> = [
		{ key: 'classifier', label: 'Classifier' },
		{ key: 'forecast', label: '5-minute forecast' }
	];
	const TRAIN_SOURCES: Array<{ key: TrainSource; label: string }> = [
		{ key: 'real', label: 'Real ESP32 recordings' },
		{ key: 'synthetic', label: 'Synthetic (dev only)' }
	];

	let info = $state<ModelResponse | null>(null);
	let activeTab = $state<Tab>('classifier');
	let trainChoice = $state<TrainSource>('real');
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

	/** Signed difference against a baseline, e.g. "+6.2% vs no trend" */
	function versus(delta: number, digits: number, suffix: string): string {
		return `${delta >= 0 ? '+' : ''}${delta.toFixed(digits)}${suffix}`;
	}
</script>

<svelte:head>
	<title>Model — Airami</title>
</svelte:head>

<div class="flex flex-col gap-5">
	<div class="flex flex-wrap items-end justify-between gap-x-4 gap-y-3">
		<div>
			<h1 class="page-title">Model</h1>
			<p class="mt-1 max-w-[68ch] text-xs leading-relaxed text-[var(--muted)]">
				Random Forest classifier (AMAN / BERESIKO / BAHAYA) and 5-minute trend forecaster powered by the Python ML sidecar.
			</p>
		</div>

		{#if realtime.status?.control_locked}
			<PasswordField />
		{/if}
	</div>

	{#if notice}
		<p class="notice {notice.ok ? 'tone-aman' : 'tone-bahaya'}" role="status">{notice.text}</p>
	{/if}

	<section class="card p-5">
		<div class="flex flex-wrap items-center justify-between gap-3">
			<Segmented
				label="Training data"
				options={TRAIN_SOURCES}
				value={trainChoice}
				onselect={(k) => (trainChoice = k)}
			/>

			<div class="flex flex-wrap gap-2 max-sm:w-full max-sm:*:flex-1">
				{#if trainChoice === 'synthetic'}
					<button type="button" disabled={busy !== null || !info?.ml_online} onclick={genSynthetic} class="btn">
						{busy === 'synthetic' ? 'Generating…' : 'Generate synthetic sessions'}
					</button>
				{/if}

				<button
					type="button"
					disabled={busy !== null || !info?.ml_online || !selectedFile?.exists}
					onclick={runTrain}
					class="btn btn-primary"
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

	<Segmented label="Model" options={TABS} value={activeTab} onselect={(k) => (activeTab = k)} />

	{#if activeTab === 'classifier'}
		{#if !clf}
			<div class="card border-dashed p-8 text-center text-xs text-[var(--muted)]">No classifier trained yet.</div>
		{:else}
			{#if clf.synthetic}
				<p class="notice tone-bahaya">
					Trained on <span class="font-semibold">synthetic</span> data. For development only — does not satisfy the real-data guideline.
				</p>
			{:else if clf.rows < (info?.min_rows ?? 150)}
				<p class="notice tone-beresiko">
					Trained on {clf.rows} rows; the guideline requires at least {info?.min_rows ?? 150}.
				</p>
			{/if}

			<p class="tabular text-xs text-[var(--muted)]">
				Trained {formatDateTime(clf.trained_at)} from {clf.dataset}
				· {clf.rows} clean rows ({clf.train_rows} train / {clf.test_rows} test)
			</p>

			<div class="grid grid-cols-2 gap-4 max-lg:*:last:col-span-2 lg:grid-cols-5">
				<StatCard label="Accuracy" value={formatPercent(clf.accuracy, 1)} />
				<StatCard label="Precision" value={formatPercent(clf.precision_macro, 1)} />
				<StatCard label="Recall" value={formatPercent(clf.recall_macro, 1)} />
				<StatCard label="F1-score" value={formatPercent(clf.f1_macro, 1)} />
				<StatCard
					label="{clf.cv_folds}-fold CV"
					value={formatPercent(clf.cv_accuracy_mean, 1)}
					detail="± {formatPercent(clf.cv_accuracy_std, 1)}"
				/>
			</div>

			<div class="grid grid-cols-1 gap-4 lg:grid-cols-2">
				<div class="card min-w-0 p-5">
					<ConfusionMatrix
						title="Confusion matrix (test set)"
						labels={clf.labels}
						matrix={clf.confusion_matrix}
					/>
				</div>

				<div class="card flex flex-col gap-4 p-5">
					<h4 class="eyebrow">Feature importance</h4>
					<div class="flex flex-1 flex-col justify-between gap-3">
						{#each sortedImportances as [feat, val] (feat)}
							<div class="flex items-center gap-3">
								<span class="tabular w-24 shrink-0 text-xs">{feat}</span>
								<div class="well h-2.5 flex-1 overflow-hidden rounded-full">
									<div
										class="h-full rounded-full [background:var(--accent-fill)]"
										style="width: {(val / maxImp) * 100}%"
									></div>
								</div>
								<span class="tabular w-12 shrink-0 text-right text-xs text-[var(--muted)]">{formatPercent(val, 1)}</span>
							</div>
						{/each}
					</div>
				</div>
			</div>

			<div class="card p-5">
				<h3 class="mb-3 text-sm font-semibold">Per-class results</h3>
				<div class="overflow-x-auto">
					<table class="data-table">
						<thead>
							<tr>
								<th>Class</th>
								<th>Precision</th>
								<th>Recall</th>
								<th>F1-score</th>
								<th>Support</th>
							</tr>
						</thead>
						<tbody>
							{#each clf.labels as label (label)}
								<tr>
									<td class="font-medium">{label}</td>
									<td>{formatPercent(clf.per_class[label]?.precision ?? 0, 1)}</td>
									<td>{formatPercent(clf.per_class[label]?.recall ?? 0, 1)}</td>
									<td>{formatPercent(clf.per_class[label]?.['f1-score'] ?? 0, 1)}</td>
									<td>{Math.round(clf.per_class[label]?.support ?? 0)}</td>
								</tr>
							{/each}
						</tbody>
					</table>
				</div>
			</div>

			<div class="card flex flex-wrap items-center justify-between gap-3 p-5">
				<div>
					<h3 class="text-sm font-semibold">Deploy to ESP32</h3>
					<p class="mt-0.5 text-xs text-[var(--muted)]">
						Export compact <code class="tabular">edge_model.py</code> tables and upload precompiled <code class="tabular">.mpy</code> via <code class="tabular">tools/deploy</code>.
					</p>
				</div>
				<div class="flex flex-wrap gap-2 max-sm:w-full max-sm:*:flex-1">
					<button type="button" disabled={busy !== null || !info?.ml_online} onclick={writeEdge} class="btn">
						{busy === 'export' ? 'Writing…' : 'Write edge_model.py'}
					</button>
					<a
						href={edgeModelDownloadUrl()}
						download
						rel="external"
						onclick={(e) => handleDownloadClick(e, edgeModelDownloadUrl())}
						class="btn"
					>
						Download edge_model.py
					</a>
				</div>
			</div>

			<div class="card p-5">
				<h3 class="mb-3 text-sm font-semibold">Data cleaning</h3>
				<dl class="grid grid-cols-2 gap-3 sm:grid-cols-3 xl:grid-cols-6">
					{#each [
						{ label: 'Rows in', value: clf.cleaning.rows_in },
						{ label: 'Missing', value: -clf.cleaning.dropped_missing },
						{ label: 'Bad label', value: -clf.cleaning.dropped_unknown_label },
						{ label: 'Out of range', value: -clf.cleaning.dropped_out_of_range },
						{ label: 'Duplicates', value: -clf.cleaning.dropped_duplicates },
						{ label: 'Rows used', value: clf.cleaning.rows_out }
					] as step (step.label)}
						<div class="well p-2.5">
							<dt class="text-xs text-[var(--muted)]">{step.label}</dt>
							<dd class="tabular mt-0.5 font-medium">{step.value}</dd>
						</div>
					{/each}
				</dl>
			</div>
		{/if}
	{:else if !fc}
		<div class="card border-dashed p-8 text-center text-xs text-[var(--muted)]">
			No forecast model trained yet. Needs at least 3 continuous sessions longer than 7 minutes.
		</div>
	{:else}
		{#if fc.synthetic}
			<p class="notice tone-bahaya">
				Trained on <span class="font-semibold">synthetic</span> data (development only).
			</p>
		{/if}
		<p class="tabular text-xs text-[var(--muted)]">
			Trained {formatDateTime(fc.trained_at)} from {fc.dataset}
			· {fc.samples} samples from {fc.sessions} sessions ({fc.cv_folds}-fold grouped CV)
		</p>
		<div class="grid grid-cols-2 gap-4 lg:grid-cols-4">
			<StatCard
				label="Class accuracy"
				value={formatPercent(fc.model.accuracy, 1)}
				detail={versus((fc.model.accuracy - fc.baseline.accuracy) * 100, 1, '% vs no trend')}
			/>
			<StatCard
				label="Class F1-score"
				value={formatPercent(fc.model.f1_macro, 1)}
				detail={versus((fc.model.f1_macro - fc.baseline.f1_macro) * 100, 1, '% vs no trend')}
			/>
			<StatCard
				label="Temperature MAE"
				value={fc.mae.temperature.model.toFixed(2)}
				unit="°C"
				detail={versus(fc.mae.temperature.model - fc.mae.temperature.persistence, 2, ' vs persistence')}
			/>
			<StatCard
				label="Gas score MAE"
				value={fc.mae.sg.model.toFixed(2)}
				detail={versus(fc.mae.sg.model - fc.mae.sg.persistence, 2, ' vs persistence')}
			/>
		</div>

		<div class="card p-5">
			<ConfusionMatrix
				title="Class in 5 minutes (out-of-session CV)"
				labels={fc.labels}
				matrix={fc.confusion_matrix}
			/>
		</div>
	{/if}
</div>
