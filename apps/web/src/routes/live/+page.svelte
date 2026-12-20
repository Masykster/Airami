<script lang="ts">
	import { realtime } from '$lib/realtime.svelte';
	import { admin } from '$lib/admin.svelte';
	import { sendCommand, updateSimulator } from '$lib/api';
	import { COMMAND_GROUPS, type CommandName } from '$lib/types';
	import LedPanel from '$lib/components/LedPanel.svelte';
	import DeviceState from '$lib/components/DeviceState.svelte';
	import ForecastCard from '$lib/components/ForecastCard.svelte';
	import UPlotChart from '$lib/components/UPlotChart.svelte';

	let cmdBusy = $state<string | null>(null);
	let cmdNotice = $state<{ ok: boolean; text: string } | null>(null);
	let scenarioBusy = $state(false);

	const latest = $derived(realtime.latest);
	const recent = $derived(realtime.recent);
	const synthetic = $derived(Boolean(realtime.metrics?.classifier?.synthetic));

	const timestamps = $derived(recent.map((r) => r.ts));
	const sgSeries = $derived(recent.map((r) => r.sg));
	const tempSeries = $derived(recent.map((r) => r.temperature));
	const humSeries = $derived(recent.map((r) => r.humidity));
	const mq2Series = $derived(recent.map((r) => r.mq2));
	const conditions = $derived(recent.map((r) => r.prediction));

	const fc = $derived(realtime.forecast);
	const fcTemp = $derived(fc ? { ts: fc.at_ts, value: fc.values.temperature } : null);
	const fcSg = $derived(fc ? { ts: fc.at_ts, value: fc.values.sg } : null);

	function baselineDelta(current: number | null | undefined, vals: Array<number | null>, unit: string, digits: number): string {
		if (current == null) return 'No reading';
		const first = vals.find((v) => v != null);
		if (first == null) return 'Live';
		const diff = current - first;
		if (Math.abs(diff) < (digits > 0 ? 0.1 : 1)) return 'Steady over 10m';
		return `${diff > 0 ? '+' : ''}${diff.toFixed(digits)}${unit} in 10m`;
	}

	async function onScenarioChange(event: Event) {
		const target = event.currentTarget as HTMLSelectElement;
		scenarioBusy = true;
		try {
			realtime.status = await updateSimulator({ scenario: target.value });
		} finally {
			scenarioBusy = false;
		}
	}

	async function runCmd(cmd: CommandName) {
		cmdBusy = cmd;
		cmdNotice = null;
		try {
			await sendCommand(cmd, realtime.status?.control_locked ? admin.password : undefined);
			cmdNotice = { ok: true, text: `Sent ${cmd}` };
		} catch (err) {
			cmdNotice = { ok: false, text: err instanceof Error ? err.message : 'Command failed' };
		} finally {
			cmdBusy = null;
		}
	}
</script>

<svelte:head>
	<title>Live Monitor — Airami</title>
</svelte:head>

<div class="flex flex-col gap-5">
	<div class="flex flex-wrap items-end justify-between gap-4">
		<div>
			<h1 class="text-2xl font-semibold tracking-tight text-[var(--fg)]">Live monitor</h1>
			<p class="mt-1 text-xs text-[var(--muted)]">
				{#if latest}
					{latest.source === 'sim' ? 'Simulation' : 'ESP32'}
					· updated {realtime.ageSec !== null ? `${Math.round(realtime.ageSec)} s ago` : '–'}
					{#if realtime.latencyMs !== null}
						· push latency <span class="tabular text-[var(--fg)]">{realtime.latencyMs} ms</span>
					{/if}
				{:else}
					Waiting for telemetry. Power on the ESP32 or enable simulation mode in the header.
				{/if}
			</p>
		</div>

		{#if realtime.status?.simulator_running}
			<label class="flex items-center gap-2 text-xs text-[var(--muted)]">
				<span>Scenario</span>
				<select
					value={realtime.status.scenario}
					onchange={onScenarioChange}
					disabled={scenarioBusy}
					class="rounded-lg border border-[var(--border)] bg-[var(--surface)] px-2.5 py-1.5 text-xs text-[var(--fg)] outline-none focus:border-[var(--accent)]"
				>
					{#each realtime.status.scenarios as s (s)}
						<option value={s}>{s}</option>
					{/each}
				</select>
			</label>
		{/if}
	</div>

	{#if latest && realtime.isOffline}
		<div class="rounded-lg border border-[var(--led-beresiko)]/40 bg-[var(--led-beresiko)]/10 px-4 py-2.5 text-xs text-[var(--led-beresiko-text)]">
			{latest.source === 'sim' ? 'Simulation' : 'ESP32'} offline — last reading was {Math.round(realtime.ageSec ?? 0)} s ago.
		</div>
	{/if}

	<div class="grid grid-cols-1 gap-4 lg:grid-cols-12">
		<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-5 lg:col-span-7">
			<LedPanel
				prediction={latest?.prediction ?? null}
				confidence={latest?.confidence ?? null}
				probabilities={latest?.probabilities ?? null}
				inference={latest?.inference ?? null}
				{synthetic}
			/>
		</div>
		<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-5 lg:col-span-5">
			<DeviceState {latest} metrics={realtime.metrics} />
		</div>
	</div>

	<div class="grid grid-cols-2 gap-4 lg:grid-cols-4">
		<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-4">
			<div class="text-xs text-[var(--muted)]">Temperature</div>
			<div class="tabular mt-1 text-2xl font-medium text-[var(--fg)] sm:text-3xl">
				{latest?.temperature != null ? `${latest.temperature.toFixed(1)}` : '–'}<span class="ml-0.5 text-sm text-[var(--muted)]">°C</span>
			</div>
			<div class="tabular mt-1 text-[11px] text-[var(--muted)]">
				{baselineDelta(latest?.temperature, tempSeries, ' °C', 1)}
			</div>
		</div>

		<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-4">
			<div class="text-xs text-[var(--muted)]">Humidity</div>
			<div class="tabular mt-1 text-2xl font-medium text-[var(--fg)] sm:text-3xl">
				{latest?.humidity != null ? `${Math.round(latest.humidity)}` : '–'}<span class="ml-0.5 text-sm text-[var(--muted)]">%</span>
			</div>
			<div class="tabular mt-1 text-[11px] text-[var(--muted)]">
				{baselineDelta(latest?.humidity, humSeries, ' %', 0)}
			</div>
		</div>

		<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-4">
			<div class="text-xs text-[var(--muted)]">Gas · MQ-2 ADC</div>
			<div class="tabular mt-1 text-2xl font-medium text-[var(--fg)] sm:text-3xl">
				{latest?.mq2 != null ? Math.round(latest.mq2) : '–'}
			</div>
			<div class="tabular mt-1 text-[11px] text-[var(--muted)]">
				{baselineDelta(latest?.mq2, mq2Series, '', 0)}
			</div>
		</div>

		<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-4">
			<div class="text-xs text-[var(--muted)]">Light · LDR ADC</div>
			<div class="tabular mt-1 text-2xl font-medium text-[var(--fg)] sm:text-3xl">
				{latest?.light != null ? Math.round(latest.light) : '–'}
			</div>
			<div class="tabular mt-1 text-[11px] text-[var(--muted)]">
				SV score: {latest?.sv != null ? Math.round(latest.sv) : '–'}
			</div>
		</div>
	</div>

	<ForecastCard forecast={realtime.forecast} {latest} />

	<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-4 sm:p-5">
		<UPlotChart
			title="Gas score (SG, 0–100) · last 10 minutes"
			{timestamps}
			series={[{ label: 'SG', values: sgSeries, color: '#3b72e0', width: 2 }]}
			height={260}
			yRange={[0, 100]}
			digits={0}
			{conditions}
			forecastPoint={fcSg}
		/>
	</div>

	<div class="grid grid-cols-1 gap-4 lg:grid-cols-3">
		<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-4">
			<UPlotChart
				title="Temperature (°C)"
				{timestamps}
				series={[{ label: 'Temp', values: tempSeries, color: '#3b72e0' }]}
				height={180}
				unit=" °C"
				digits={1}
				forecastPoint={fcTemp}
			/>
		</div>
		<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-4">
			<UPlotChart
				title="Humidity (%)"
				{timestamps}
				series={[{ label: 'RH', values: humSeries, color: '#85858d' }]}
				height={180}
				unit=" %"
				digits={0}
			/>
		</div>
		<div class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-4">
			<UPlotChart
				title="Gas sensor (MQ-2 ADC)"
				{timestamps}
				series={[{ label: 'MQ-2', values: mq2Series, color: '#b8b8be' }]}
				height={180}
				digits={0}
			/>
		</div>
	</div>

	<section class="rounded-[10px] border border-[var(--border)] bg-[var(--surface)] p-5">
		<div class="flex flex-wrap items-center justify-between gap-3">
			<div>
				<h2 class="text-sm font-semibold text-[var(--fg)]">Device control</h2>
				<p class="mt-0.5 text-xs text-[var(--muted)]">
					{#if !realtime.status?.mqtt_configured}
						MQTT is not configured on the API server. Set <code class="tabular">AIRAMI_MQTT_HOST</code> to enable live commands.
					{:else if !realtime.status?.mqtt_connected}
						MQTT disconnected. Commands are disabled until the broker reconnects.
					{:else}
						Any manual command switches the ESP32 to MANUAL mode and returns to AUTO after 5 minutes.
					{/if}
				</p>
			</div>

			{#if realtime.status?.control_locked}
				<label class="flex items-center gap-2 text-xs text-[var(--muted)]">
					<span>Password</span>
					<input
						type="password"
						value={admin.password}
						oninput={(e) => admin.set((e.currentTarget as HTMLInputElement).value)}
						placeholder="Control password"
						class="w-44 rounded-lg border border-[var(--border)] bg-[var(--bg)] px-2.5 py-1.5 text-xs text-[var(--fg)] outline-none focus:border-[var(--accent)]"
					/>
				</label>
			{/if}
		</div>

		{#if cmdNotice}
			<p
				class="mt-3 rounded-lg border px-3 py-2 text-xs {cmdNotice.ok
					? 'border-[var(--led-aman)]/40 bg-[var(--led-aman)]/10 text-[var(--led-aman-text)]'
					: 'border-[var(--led-bahaya)]/40 bg-[var(--led-bahaya)]/10 text-[var(--led-bahaya-text)]'}"
			>
				{cmdNotice.text}
			</p>
		{/if}

		<div class="mt-4 grid grid-cols-1 gap-3 md:grid-cols-3">
			{#each COMMAND_GROUPS as group (group.title)}
				<div class="rounded-lg border border-[var(--border)] bg-[var(--bg-subtle)] p-3">
					<div class="mb-2 text-[11px] font-medium tracking-wide text-[var(--muted)] uppercase">
						{group.title}
					</div>
					<div class="grid grid-cols-2 gap-2">
						{#each group.commands as cmd (cmd.id)}
							<button
								type="button"
								onclick={() => runCmd(cmd.id)}
								disabled={!realtime.status?.mqtt_connected || cmdBusy !== null}
								class="cursor-pointer rounded-lg border border-[var(--border)] bg-[var(--surface)] px-3 py-2 text-xs font-medium text-[var(--fg)] transition hover:bg-[var(--surface-2)] active:scale-[0.98] disabled:cursor-not-allowed disabled:opacity-45"
							>
								{cmdBusy === cmd.id ? 'Sending…' : cmd.label}
							</button>
						{/each}
					</div>
				</div>
			{/each}
		</div>
	</section>
</div>
