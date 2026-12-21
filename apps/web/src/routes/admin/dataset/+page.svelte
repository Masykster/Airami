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
	import { handleDownloadClick } from '$lib/platform';
	import { LABELS, LABEL_COLOR, type DatasetResponse, type Label } from '$lib/types';
	import ConditionBar from '$lib/components/ConditionBar.svelte';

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
	<div class="flex flex-wrap items-end justify-between gap-4">
		<div>
			<h1 class="text-2xl font-semibold tracking-tight text-[var(--fg)]">Dataset</h1>
			<p class="mt-1 max-w-[68ch] text-xs leading-relaxed text-[var(--muted)]">
				Record real ESP32 readings while staging each condition. Simulated readings are strictly excluded from training datasets.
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
		<div class="flex flex-wrap items-center justify-between gap-2">
			<h2 class="text-sm font-semibold text-[var(--fg)]">Recording</h2>
			<span class="text-xs text-[var(--muted)]">
				ESP32:
				<span class="font-medium {dataset?.device_online ? 'text-[var(--led-aman-text)]' : 'text-[var(--muted)]'}">
					{dataset?.device_online ? 'Online' : 'Offline'}
				</span>
			</span>
		</div>

		{#if recordingLabel}
			<div class="mt-3 rounded-lg border border-[var(--led-bahaya)]/40 bg-[var(--led-bahaya)]/10 px-4 py-3 text-xs text-[var(--led-bahaya-text)]">
				Recording every incoming ESP32 reading as <span class="font-semibold">{recordingLabel}</span>.
			</div>

			<div class="mt-4 flex flex-wrap items-center justify-between gap-3">
				<div class="flex flex-wrap items-center gap-2">
					<span class="text-xs text-[var(--muted)]">Switch condition without stopping:</span>
					<div class="inline-flex rounded-lg border border-[var(--border)] bg-[var(--bg-subtle)] p-0.5">
						{#each LABELS as label (label)}
							<button
								type="button"
								disabled={busy || recordingLabel === label}
								onclick={() => startOrSwitch(label)}
								class="flex cursor-pointer items-center gap-1.5 rounded-md px-3 py-1.5 text-xs font-medium transition disabled:cursor-default {recordingLabel === label
									? 'bg-[var(--surface)] text-[var(--fg)]'
									: 'text-[var(--muted)] hover:text-[var(--fg)]'}"
							>
								<span class="h-2 w-2 rounded-full" style="background-color: {LABEL_COLOR[label]}"></span>
								{label}
							</button>
						{/each}
					</div>
				</div>

				<button
					type="button"
					disabled={busy}
					onclick={stopRec}
					class="cursor-pointer rounded-lg bg-[var(--led-bahaya)] px-4 py-2 text-xs font-medium text-white transition hover:opacity-90 active:scale-[0.98] disabled:opacity-50"
				>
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
				<div class="inline-flex rounded-lg border border-[var(--border)] bg-[var(--bg-subtle)] p-0.5">
					{#each LABELS as label (label)}
						<button
							type="button"
							onclick={() => (selectedLabel = label)}
							class="flex cursor-pointer items-center gap-1.5 rounded-md px-3 py-1.5 text-xs font-medium transition {selectedLabel === label
								? 'bg-[var(--surface)] text-[var(--fg)]'
								: 'text-[var(--muted)] hover:text-[var(--fg)]'}"
						>
							<span class="h-2 w-2 rounded-full" style="background-color: {LABEL_COLOR[label]}"></span>
							{label}
						</button>
					{/each}
				</div>

				<button
					type="button"
					disabled={busy || !dataset?.device_online}
					onclick={() => startOrSwitch(selectedLabel)}
					class="cursor-pointer rounded-lg bg-[var(--accent)] px-4 py-2 text-xs font-medium text-white transition hover:bg-[var(--accent-hover)] active:scale-[0.98] disabled:cursor-not-allowed disabled:opacity-45"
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

	<section class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-5">
		<div class="grid grid-cols-1 items-center gap-5 md:grid-cols-3">
			<div>
				<div class="text-xs text-[var(--muted)]">Labelled ESP32 rows</div>
				<div class="tabular mt-1 text-3xl font-medium text-[var(--fg)]">{dataset?.total ?? 0}</div>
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
			<p class="mt-4 rounded-lg border border-[var(--led-aman)]/40 bg-[var(--led-aman)]/10 px-3 py-2 text-xs text-[var(--led-aman-text)]">
				Dataset meets the guideline: at least {dataset.min_rows} real rows and all 3 labels.
			</p>
		{:else if dataset && dataset.total >= dataset.min_rows}
			<p class="mt-4 rounded-lg border border-[var(--led-beresiko)]/40 bg-[var(--led-beresiko)]/10 px-3 py-2 text-xs text-[var(--led-beresiko-text)]">
				Enough rows, but at least one class label is still missing.
			</p>
		{/if}
	</section>

	<section class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-5">
		<div class="flex flex-wrap items-center justify-between gap-3">
			<div>
				<h2 class="text-sm font-semibold text-[var(--fg)]">Export</h2>
				<p class="mt-0.5 text-xs text-[var(--muted)]">
					Writes <code class="tabular">data/dataset.csv</code> for model training.
				</p>
			</div>
			<div class="flex items-center gap-2">
				<button
					type="button"
					disabled={busy || (dataset?.total ?? 0) === 0}
					onclick={saveCsv}
					class="cursor-pointer rounded-lg border border-[var(--border)] bg-[var(--surface-2)] px-3.5 py-2 text-xs font-medium text-[var(--fg)] transition hover:bg-[var(--border)] disabled:cursor-not-allowed disabled:opacity-45"
				>
					Save dataset CSV
				</button>
				<a
					href={datasetCsvUrl()}
					download
					rel="external"
					onclick={(e) => handleDownloadClick(e, datasetCsvUrl())}
					class="inline-flex items-center justify-center rounded-lg border border-[var(--border)] bg-[var(--surface)] px-3.5 py-2 text-xs font-medium text-[var(--fg)] transition hover:bg-[var(--surface-2)]"
				>
					Download CSV
				</a>
			</div>
		</div>

		{#if dataset && dataset.rows.length > 0}
			<div class="mt-4 overflow-x-auto rounded-lg border border-[var(--border)]">
				<table class="w-full text-left text-xs">
					<thead class="bg-[var(--bg-subtle)] text-[var(--muted)]">
						<tr>
							<th class="px-3 py-2 font-medium">Time</th>
							<th class="px-3 py-2 font-medium">Temp</th>
							<th class="px-3 py-2 font-medium">RH</th>
							<th class="px-3 py-2 font-medium">MQ-2</th>
							<th class="px-3 py-2 font-medium">SG</th>
							<th class="px-3 py-2 font-medium">Label</th>
						</tr>
					</thead>
					<tbody class="divide-y divide-[var(--border)] tabular">
						{#each dataset.rows.slice(-200).reverse() as r (r.id ?? r.ts)}
							<tr class="hover:bg-[var(--surface-2)]/50">
								<td class="whitespace-nowrap px-3 py-1.5 text-[var(--muted)]">
									{new Date(r.ts * 1000).toLocaleString('en-GB', { hour12: false })}
								</td>
								<td class="px-3 py-1.5">{r.temperature?.toFixed(1) ?? '–'}</td>
								<td class="px-3 py-1.5">{r.humidity != null ? Math.round(r.humidity) : '–'}</td>
								<td class="px-3 py-1.5">{r.mq2 != null ? Math.round(r.mq2) : '–'}</td>
								<td class="px-3 py-1.5">{r.sg != null ? r.sg.toFixed(1) : '–'}</td>
								<td class="px-3 py-1.5 font-medium">{r.label ?? '–'}</td>
							</tr>
						{/each}
					</tbody>
				</table>
			</div>
		{:else}
			<p class="mt-4 text-xs text-[var(--muted)]">No labelled ESP32 rows recorded yet.</p>
		{/if}
	</section>

	<section class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-5">
		<h2 class="text-sm font-semibold text-[var(--fg)]">Discard a label</h2>
		<p class="mt-1 text-xs text-[var(--muted)]">
			Removes the label from recorded device rows while keeping raw telemetry history intact.
		</p>
		<div class="mt-3 flex flex-wrap items-center gap-3">
			<select
				bind:value={discardLabel}
				class="rounded-lg border border-[var(--border)] bg-[var(--bg)] px-2.5 py-1.5 text-xs text-[var(--fg)] outline-none focus:border-[var(--accent)]"
			>
				{#each LABELS as l (l)}
					<option value={l}>{l}</option>
				{/each}
			</select>
			<label class="flex items-center gap-2 text-xs text-[var(--muted)]">
				<input type="checkbox" bind:checked={confirmDiscard} class="accent-[var(--led-bahaya)]" />
				<span>Confirm discarding every {discardLabel} label</span>
			</label>
			<button
				type="button"
				disabled={busy || !confirmDiscard}
				onclick={discard}
				class="cursor-pointer rounded-lg border border-[var(--led-bahaya)]/50 px-3 py-1.5 text-xs font-medium text-[var(--led-bahaya-text)] transition hover:bg-[var(--led-bahaya)]/10 disabled:cursor-not-allowed disabled:opacity-45"
			>
				Discard
			</button>
		</div>
	</section>
</div>
