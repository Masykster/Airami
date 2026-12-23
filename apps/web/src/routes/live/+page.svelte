<script lang="ts">
	import { realtime } from '$lib/realtime.svelte';
	import { admin } from '$lib/admin.svelte';
	import { sendCommand, updateSimulator } from '$lib/api';
	import { formatDay, formatDuration } from '$lib/format';
	import { stableFor, trendText } from '$lib/insights';
	import { COMMAND_GROUPS, type CommandName } from '$lib/types';
	import DeviceState from '$lib/components/DeviceState.svelte';
	import ForecastCard from '$lib/components/ForecastCard.svelte';
	import LedPanel from '$lib/components/LedPanel.svelte';
	import PasswordField from '$lib/components/PasswordField.svelte';
	import StatCard from '$lib/components/StatCard.svelte';
	import TelemetryStatus from '$lib/components/TelemetryStatus.svelte';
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

	const facts = $derived.by(() => {
		const model = latest?.inference === 'edge' ? latest.device_model : realtime.metrics?.classifier?.trained_at;
		return [
			{ label: 'Stable for', value: stableFor(recent) },
			{ label: 'Classified by', value: latest?.inference ? (latest.inference === 'edge' ? 'ESP32' : 'ML sidecar') : null },
			{ label: 'Model from', value: model ? formatDay(model) : null }
		];
	});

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
	<div class="flex flex-wrap items-end justify-between gap-x-4 gap-y-3">
		<div>
			<h1 class="page-title">Live monitor</h1>
			<TelemetryStatus />
		</div>

		{#if realtime.status?.simulator_running}
			<label class="flex items-center gap-2 text-xs text-[var(--muted)] max-sm:w-full">
				<span>Scenario</span>
				<select
					value={realtime.status.scenario}
					onchange={onScenarioChange}
					disabled={scenarioBusy}
					class="field max-sm:flex-1"
				>
					{#each realtime.status.scenarios as s (s)}
						<option value={s}>{s}</option>
					{/each}
				</select>
			</label>
		{/if}
	</div>

	{#if latest && realtime.isOffline}
		<p class="notice tone-beresiko">
			{latest.source === 'sim' ? 'Simulation' : 'ESP32'} offline — last reading was {formatDuration(realtime.ageSec ?? 0)} ago.
		</p>
	{/if}

	<div class="grid grid-cols-1 gap-4 lg:grid-cols-12">
		<div class="card p-5 lg:col-span-7">
			<LedPanel
				prediction={latest?.prediction ?? null}
				confidence={latest?.confidence ?? null}
				probabilities={latest?.probabilities ?? null}
				{synthetic}
				{facts}
			/>
		</div>
		<div class="card p-5 lg:col-span-5">
			<DeviceState {latest} modelOutdated={realtime.modelSync === 'outdated'} />
		</div>
	</div>

	<div class="grid grid-cols-2 gap-4 lg:grid-cols-4">
		<StatCard
			label="Temperature"
			value={latest?.temperature?.toFixed(1) ?? '–'}
			unit="°C"
			detail={trendText(recent, 'temperature', ' °C', 1)}
			icon="temperature"
		/>
		<StatCard
			label="Humidity"
			value={latest?.humidity?.toFixed(0) ?? '–'}
			unit="%"
			detail={trendText(recent, 'humidity', ' %')}
			icon="humidity"
		/>
		<StatCard
			label="Gas · MQ-2 ADC"
			value={latest?.mq2?.toFixed(0) ?? '–'}
			detail={trendText(recent, 'mq2')}
			icon="gas"
		/>
		<StatCard
			label="Light · LDR ADC"
			value={latest?.light?.toFixed(0) ?? '–'}
			detail="SV score: {latest?.sv?.toFixed(0) ?? '–'}"
			icon="sun"
		/>
	</div>

	<ForecastCard forecast={realtime.forecast} {latest} />

	<div class="card sm:p-5">
		<UPlotChart
			title="Gas score (SG, 0–100) · last 10 minutes"
			{timestamps}
			series={[{ label: 'SG', values: sgSeries, color: 'var(--accent)', width: 2 }]}
			height={260}
			yRange={[0, 100]}
			digits={0}
			{conditions}
			forecastPoint={fcSg}
		/>
	</div>

	<div class="grid grid-cols-1 gap-4 lg:grid-cols-3">
		<div class="card min-w-0">
			<UPlotChart
				title="Temperature (°C)"
				{timestamps}
				series={[{ label: 'Temp', values: tempSeries, color: 'var(--accent)' }]}
				height={180}
				unit=" °C"
				digits={1}
				forecastPoint={fcTemp}
			/>
		</div>
		<div class="card min-w-0">
			<UPlotChart
				title="Humidity (%)"
				{timestamps}
				series={[{ label: 'RH', values: humSeries, color: 'var(--series-alt)' }]}
				height={180}
				unit=" %"
				digits={0}
			/>
		</div>
		<div class="card min-w-0">
			<UPlotChart
				title="Gas sensor (MQ-2 ADC)"
				{timestamps}
				series={[{ label: 'MQ-2', values: mq2Series, color: 'var(--axis)' }]}
				height={180}
				digits={0}
			/>
		</div>
	</div>

	<section class="card p-5">
		<div class="flex flex-wrap items-center justify-between gap-3">
			<div>
				<h2 class="text-sm font-semibold">Device control</h2>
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
				<PasswordField label="Password" />
			{/if}
		</div>

		{#if cmdNotice}
			<p class="notice mt-3 {cmdNotice.ok ? 'tone-aman' : 'tone-bahaya'}" role="status">{cmdNotice.text}</p>
		{/if}

		<div class="mt-4 grid grid-cols-1 gap-3 md:grid-cols-3">
			{#each COMMAND_GROUPS as group (group.title)}
				<div class="well p-3">
					<h3 class="eyebrow mb-2 text-[11.5px]">{group.title}</h3>
					<div class="grid grid-cols-2 gap-2">
						{#each group.commands as cmd (cmd.id)}
							<button
								type="button"
								onclick={() => runCmd(cmd.id)}
								disabled={!realtime.status?.mqtt_connected || cmdBusy !== null}
								class="btn"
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
