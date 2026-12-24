<script lang="ts">
	import { updateSimulator } from '$lib/api';
	import { formatDuration } from '$lib/format';
	import { realtime } from '$lib/realtime.svelte';
	import type { RuntimeStatus } from '$lib/types';

	let busy = $state(false);
	let error = $state<string | null>(null);

	const status = $derived(realtime.status);

	const sections = $derived([
		{
			title: 'Realtime hub',
			ok: realtime.connected,
			facts: [
				{ label: 'WebSocket', value: realtime.connected ? 'Connected' : realtime.reconnecting ? 'Reconnecting' : 'Connecting' },
				{ label: 'Push latency', value: realtime.latencyMs === null ? null : `${realtime.latencyMs} ms` },
				{ label: 'Open browsers', value: status?.ws_clients },
				{ label: 'Control password', value: status && (status.control_locked ? 'Set' : 'Not set') }
			]
		},
		{
			title: 'ESP32 over MQTT',
			ok: Boolean(status?.mqtt_connected),
			facts: [
				{ label: 'Broker', value: status && (status.mqtt_connected ? 'Connected' : status.mqtt_configured ? 'Disconnected' : 'Not configured') },
				{ label: 'Topic', value: status?.mqtt_topic },
				{ label: 'Last error', value: status?.mqtt_error },
				{
					label: 'Last reading',
					value: realtime.latest?.source === 'device' ? `${formatDuration(realtime.ageSec ?? 0)} ago` : null
				}
			]
		},
		{
			title: 'ML sidecar',
			ok: Boolean(status?.ml_online),
			facts: [
				{ label: 'Service', value: status && (status.ml_online ? 'Online' : 'Offline') },
				{ label: 'Assistant LLM', value: status && (status.llm_configured ? 'Configured' : 'Not configured') }
			]
		}
	]);

	async function update(change: Partial<Pick<RuntimeStatus, 'scenario'>> & { running?: boolean }) {
		busy = true;
		error = null;
		try {
			realtime.status = await updateSimulator(change);
		} catch (err) {
			error = err instanceof Error ? err.message : 'Simulator update failed';
		} finally {
			busy = false;
		}
	}
</script>

<svelte:head>
	<title>System — Airami Dev</title>
</svelte:head>

<div class="flex flex-col gap-5">
	<div>
		<h1 class="page-title">System</h1>
		<p class="mt-1 text-xs text-[var(--muted)]">Connections behind the public pages, and the simulator.</p>
	</div>

	<div class="grid grid-cols-1 gap-4 lg:grid-cols-3">
		{#each sections as section (section.title)}
			<section class="card p-5">
				<h2 class="flex items-center gap-2 text-sm font-semibold">
					<span
						class="h-2 w-2 rounded-full"
						style="background-color: {section.ok ? 'var(--led-aman)' : 'var(--led-beresiko)'}"
					></span>
					{section.title}
				</h2>
				<dl class="mt-2 divide-y divide-[var(--line)]">
					{#each section.facts as fact (fact.label)}
						<div class="flex items-baseline justify-between gap-4 py-2.5">
							<dt class="shrink-0 text-xs text-[var(--muted)]">{fact.label}</dt>
							<dd class="tabular min-w-0 text-right text-xs [overflow-wrap:anywhere]">{fact.value ?? '–'}</dd>
						</div>
					{/each}
				</dl>
			</section>
		{/each}
	</div>

	<section class="card p-5">
		<h2 class="text-sm font-semibold">Simulator</h2>
		<p class="mt-0.5 max-w-[68ch] text-xs text-[var(--muted)]">
			Runs on the server, so every visitor sees it. The public pages mark it as a simulation. It waits while the ESP32 is online,
			and simulated rows never enter the training dataset.
		</p>
		{#if error}
			<p class="notice tone-bahaya mt-3" role="alert">{error}</p>
		{/if}
		{#if status}
			<div class="mt-4 flex flex-wrap items-center gap-3">
				<button
					type="button"
					onclick={() => update({ running: !status.simulator_running })}
					disabled={busy || !realtime.connected}
					class="btn {status.simulator_running ? '' : 'btn-primary'}"
				>
					{status.simulator_running ? 'Stop simulator' : 'Start simulator'}
				</button>
				<label class="flex items-center gap-2 text-xs text-[var(--muted)]">
					Scenario
					<select
						value={status.scenario}
						onchange={(e) => update({ scenario: e.currentTarget.value })}
						disabled={busy || !realtime.connected}
						class="field"
					>
						{#each status.scenarios as scenario (scenario)}
							<option value={scenario}>{scenario}</option>
						{/each}
					</select>
				</label>
			</div>
		{/if}
	</section>
</div>
