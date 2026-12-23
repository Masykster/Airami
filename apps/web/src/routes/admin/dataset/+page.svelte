<script lang="ts">
	import { onMount } from 'svelte';
	import { admin } from '$lib/admin.svelte';
	import { realtime } from '$lib/realtime.svelte';
	import {
		datasetCsvUrl,
		discardDatasetLabel,
		exportDatasetCsv,
		fetchDataset,
		setRecording
	} from '$lib/api';
	import ConditionBar from '$lib/components/ConditionBar.svelte';
	import PasswordField from '$lib/components/PasswordField.svelte';
	import Segmented from '$lib/components/Segmented.svelte';
	import { formatDateTime } from '$lib/format';
	import { handleDownloadClick } from '$lib/platform';
	import { LABELS, LABEL_COLOR, type DatasetResponse, type Label } from '$lib/types';

	const LABEL_OPTIONS = LABELS.map((l) => ({ key: l, label: l, color: LABEL_COLOR[l] }));

	let dataset = $state<DatasetResponse | null>(null);
	let selectedLabel = $state<Label>('AMAN');
	let discardLabel = $state<Label>('AMAN');
	let confirmDiscard = $state(false);
	let busy = $state(false);
	let notice = $state<{ ok: boolean; text: string } | null>(null);

	const authPw = $derived(realtime.status?.control_locked ? admin.password : undefined);
	const recordingLabel = $derived(realtime.status?.recording_label ?? dataset?.recording_label ?? null);

	async function load() {
		try {
			dataset = await fetchDataset();
		} catch (err) {
			notice = { ok: false, text: err instanceof Error ? err.message : 'Failed to load dataset' };
		}
	}

	onMount(() => {
		load();
		const id = setInterval(load, 3000);
		return () => clearInterval(id);
	});

	async function startOrSwitch(label: Label) {
		busy = true;
		notice = null;
		try {
			const updated = await setRecording(label, authPw);
			if (realtime.status) realtime.status.recording_label = updated;
			notice = { ok: true, text: `Recording ESP32 readings as ${updated}` };
			await load();
		} catch (err) {
			notice = { ok: false, text: err instanceof Error ? err.message : 'Failed to start recording' };
		} finally {
			busy = false;
		}
	}

	async function stopRec() {
		busy = true;
		notice = null;
		try {
			await setRecording(null, authPw);
			if (realtime.status) realtime.status.recording_label = null;
			notice = { ok: true, text: 'Recording stopped.' };
			await load();
		} catch (err) {
			notice = { ok: false, text: err instanceof Error ? err.message : 'Failed to stop recording' };
		} finally {
			busy = false;
		}
	}

	async function saveCsv() {
		busy = true;
		notice = null;
		try {
			const res = await exportDatasetCsv(authPw);
			notice = { ok: true, text: `Saved ${res.rows} real ESP32 rows to dataset.csv` };
			await load();
		} catch (err) {
			notice = { ok: false, text: err instanceof Error ? err.message : 'Export failed' };
		} finally {
			busy = false;
		}
	}

	async function discard() {
		busy = true;
		notice = null;
		try {
			const cleared = await discardDatasetLabel(discardLabel, authPw);
			confirmDiscard = false;
			notice = { ok: true, text: `Unlabelled ${cleared} ${discardLabel} rows (raw history kept).` };
			await load();
		} catch (err) {
			notice = { ok: false, text: err instanceof Error ? err.message : 'Discard failed' };
		} finally {
			busy = false;
		}
	}

	const allLabelsPresent = $derived(
		Boolean(dataset && LABELS.every((l) => (dataset!.label_counts[l] ?? 0) > 0))
	);
</script>

<svelte:head>
	<title>Dataset — Airami</title>
</svelte:head>

<div class="flex flex-col gap-5">
	<div class="flex flex-wrap items-end justify-between gap-x-4 gap-y-3">
		<div>
			<h1 class="page-title">Dataset</h1>
			<p class="mt-1 max-w-[68ch] text-xs leading-relaxed text-[var(--muted)]">
				Record real ESP32 readings while staging each condition. Simulated readings are strictly excluded from training datasets.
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
		<div class="flex flex-wrap items-center justify-between gap-2">
			<h2 class="text-sm font-semibold">Recording</h2>
			<span class="text-xs text-[var(--muted)]">
				ESP32:
				<span class="font-medium {dataset?.device_online ? 'text-[var(--led-aman-text)]' : ''}">
					{dataset?.device_online ? 'Online' : 'Offline'}
				</span>
			</span>
		</div>

		{#if recordingLabel}
			<p class="notice tone-bahaya mt-3">
				Recording every incoming ESP32 reading as <span class="font-semibold">{recordingLabel}</span>.
			</p>

			<div class="mt-4 flex flex-wrap items-center justify-between gap-3">
				<div class="flex flex-wrap items-center gap-2">
					<span class="text-xs text-[var(--muted)]">Switch condition without stopping:</span>
					<Segmented
						label="Recording condition"
						options={LABEL_OPTIONS}
						value={recordingLabel}
						disabled={busy}
						onselect={startOrSwitch}
					/>
				</div>

				<button type="button" disabled={busy} onclick={stopRec} class="btn btn-danger max-sm:w-full">
					Stop recording
				</button>
			</div>

			{#if dataset?.session}
				<p class="tabular mt-3 text-xs text-[var(--muted)]">
					Current session: {dataset.session.rows} rows over {dataset.session.duration_min.toFixed(1)} min
					· AMAN {dataset.session.counts.AMAN ?? 0}
					· BERESIKO {dataset.session.counts.BERESIKO ?? 0}
					· BAHAYA {dataset.session.counts.BAHAYA ?? 0}
				</p>
			{/if}
		{:else}
			<div class="mt-4 flex flex-wrap items-center justify-between gap-3">
				<Segmented
					label="Condition to record"
					options={LABEL_OPTIONS}
					value={selectedLabel}
					onselect={(l) => (selectedLabel = l)}
				/>

				<button
					type="button"
					disabled={busy || !dataset?.device_online}
					onclick={() => startOrSwitch(selectedLabel)}
					class="btn btn-primary max-sm:w-full"
				>
					Start recording
				</button>
			</div>
			{#if !dataset?.device_online}
				<p class="mt-2.5 text-xs text-[var(--muted)]">
					The ESP32 must be online over MQTT to record real labelled readings.
				</p>
			{/if}
		{/if}
	</section>

	<section class="card p-5">
		<div class="grid grid-cols-1 items-center gap-5 md:grid-cols-3">
			<div>
				<div class="text-xs text-[var(--muted)]">Labelled ESP32 rows</div>
				<div class="mt-1 text-3xl font-medium tracking-tight tabular-nums">{dataset?.total ?? 0}</div>
				<div class="tabular mt-1 text-xs text-[var(--muted)]">
					{#if (dataset?.total ?? 0) < (dataset?.min_rows ?? 150)}
						{(dataset?.min_rows ?? 150) - (dataset?.total ?? 0)} to go for guideline
					{:else}
						Goal of {dataset?.min_rows ?? 150} reached
					{/if}
				</div>
			</div>
			<div class="md:col-span-2">
				<ConditionBar
					title="Toward {dataset?.min_rows ?? 150} rows (~{Math.floor((dataset?.min_rows ?? 150) / 3)} per label)"
					counts={dataset?.label_counts ?? {}}
				/>
			</div>
		</div>

		{#if dataset && dataset.total >= dataset.min_rows && allLabelsPresent}
			<p class="notice tone-aman mt-4">
				Dataset meets the guideline: at least {dataset.min_rows} real rows and all 3 labels.
			</p>
		{:else if dataset && dataset.total >= dataset.min_rows}
			<p class="notice tone-beresiko mt-4">Enough rows, but at least one class label is still missing.</p>
		{/if}
	</section>

	<section class="card p-5">
		<div class="flex flex-wrap items-center justify-between gap-3">
			<div>
				<h2 class="text-sm font-semibold">Export</h2>
				<p class="mt-0.5 text-xs text-[var(--muted)]">
					Writes <code class="tabular">data/dataset.csv</code> for model training.
				</p>
			</div>
			<div class="flex gap-2 max-sm:w-full max-sm:*:flex-1">
				<button type="button" disabled={busy || (dataset?.total ?? 0) === 0} onclick={saveCsv} class="btn">
					Save dataset CSV
				</button>
				<a
					href={datasetCsvUrl()}
					download
					rel="external"
					onclick={(e) => handleDownloadClick(e, datasetCsvUrl())}
					class="btn"
				>
					Download CSV
				</a>
			</div>
		</div>

		{#if dataset && dataset.rows.length > 0}
			<div class="well table-scroll mt-4 rounded-2xl">
				<table class="data-table">
					<thead>
						<tr>
							<th>Time</th>
							<th>Temp</th>
							<th>RH</th>
							<th>MQ-2</th>
							<th>SG</th>
							<th>Label</th>
						</tr>
					</thead>
					<tbody>
						{#each dataset.rows.slice(-200).reverse() as r (r.id ?? r.ts)}
							<tr>
								<td class="text-[var(--muted)]">{formatDateTime(r.ts * 1000)}</td>
								<td>{r.temperature?.toFixed(1) ?? '–'}</td>
								<td>{r.humidity?.toFixed(0) ?? '–'}</td>
								<td>{r.mq2?.toFixed(0) ?? '–'}</td>
								<td>{r.sg?.toFixed(1) ?? '–'}</td>
								<td class="font-medium">{r.label ?? '–'}</td>
							</tr>
						{/each}
					</tbody>
				</table>
			</div>
		{:else}
			<p class="mt-4 text-xs text-[var(--muted)]">No labelled ESP32 rows recorded yet.</p>
		{/if}
	</section>

	<section class="card p-5">
		<h2 class="text-sm font-semibold">Discard a label</h2>
		<p class="mt-1 text-xs text-[var(--muted)]">
			Removes the label from recorded device rows while keeping raw telemetry history intact.
		</p>
		<div class="mt-3 flex flex-wrap items-center gap-3">
			<select bind:value={discardLabel} aria-label="Label to discard" class="field">
				{#each LABELS as l (l)}
					<option value={l}>{l}</option>
				{/each}
			</select>
			<label class="flex items-center gap-2 text-xs text-[var(--muted)]">
				<input type="checkbox" bind:checked={confirmDiscard} class="accent-[var(--led-bahaya)]" />
				<span>Confirm discarding every {discardLabel} label</span>
			</label>
			<button type="button" disabled={busy || !confirmDiscard} onclick={discard} class="btn btn-danger-outline">
				Discard
			</button>
		</div>
	</section>
</div>
