<script lang="ts">
	import { updateSimulator } from '$lib/api';
	import ConditionDonut from '$lib/components/ConditionDonut.svelte';
	import ForecastPie from '$lib/components/ForecastPie.svelte';
	import Icon from '$lib/components/Icon.svelte';
	import TelemetryStatus from '$lib/components/TelemetryStatus.svelte';
	import TrendLine from '$lib/components/TrendLine.svelte';
	import { formatClock, formatDuration, formatPercent } from '$lib/format';
	import {
		bucketMeans,
		conditionCounts,
		minuteMeans,
		recentEvents,
		trendText,
		ventState
	} from '$lib/insights';
	import { realtime } from '$lib/realtime.svelte';
	import { LABELS, LABEL_TONE } from '$lib/types';

	let starting = $state(false);
	let startError = $state<string | null>(null);

	const latest = $derived(realtime.latest);
	const recent = $derived(realtime.recent);
	const forecast = $derived(realtime.forecast);

	const sgTrend = $derived(bucketMeans(recent, 'sg', 40));
	const temperatureTrend = $derived(bucketMeans(recent, 'temperature', 24));
	const mix = $derived(conditionCounts(recent));
	const events = $derived(recentEvents(recent));

	// Bars share one scale with a floor of 20, so clean-air noise stays visibly low
	const minutes = $derived(minuteMeans(recent, 'sg', 7));
	const minutesMax = $derived(Math.max(20, ...minutes.map((m) => m.value ?? 0)));

	const worsens = $derived(
		Boolean(
			forecast &&
				latest?.prediction &&
				LABELS.indexOf(forecast.label) > LABELS.indexOf(latest.prediction)
		)
	);

	const link = $derived.by(() => {
		const status = realtime.status;
		if (!status) return { online: false, text: 'Connecting' };
		if (!status.mqtt_configured) return { online: false, text: 'Not configured' };
		if (!status.mqtt_connected) return { online: false, text: 'Broker offline' };
		if (latest?.source === 'device' && !realtime.isOffline) {
			return { online: true, text: 'Online', detail: `${formatDuration(realtime.ageSec ?? 0)} ago` };
		}
		return { online: false, text: 'No signal' };
	});
	const control = $derived.by(() => {
		if (!realtime.status) return { icon: 'lock', hint: 'Admin password', text: 'Connecting' } as const;
		return realtime.status.control_locked
			? ({ icon: 'lock', hint: 'Admin password', text: 'Locked' } as const)
			: ({ icon: 'unlock', hint: 'No password set', text: 'Unlocked' } as const);
	});

	const LED_TONE: Record<string, string> = {
		GREEN: 'tone-aman',
		YELLOW: 'tone-beresiko',
		RED: 'tone-bahaya',
		ALL_ON: 'tone-accent'
	};

	const deviceChecks = $derived.by(() => {
		const { mode, led, vent: rawVent, fan, engine } = latest ?? {};
		const vent = ventState(rawVent);
		const sync = realtime.modelSync;
		return [
			{
				label: 'Mode',
				on: mode === 'AUTO',
				value: mode,
				tone: mode === 'AUTO' ? 'tone-aman' : mode === 'MANUAL' ? 'tone-beresiko' : ''
			},
			{ label: 'Status LED', on: Boolean(led) && led !== 'OFF', value: led?.replace('_', ' '), tone: LED_TONE[led ?? ''] ?? '' },
			{
				label: 'Ventilation',
				on: vent === 'open',
				value: vent?.toUpperCase(),
				tone: vent === 'open' ? 'tone-aman' : vent ? 'tone-beresiko' : ''
			},
			{ label: 'Exhaust fan', on: Boolean(fan), value: fan == null ? null : fan ? 'ON' : 'OFF', tone: fan ? 'tone-accent' : '' },
			{
				label: 'Edge model',
				on: engine === 'edge-ml',
				value: engine,
				tone: engine === 'edge-ml' ? 'tone-accent' : engine ? 'tone-beresiko' : ''
			},
			{
				label: 'Model sync',
				on: sync === 'synced',
				value: sync?.toUpperCase(),
				tone: sync === 'synced' ? 'tone-aman' : sync ? 'tone-bahaya' : ''
			}
		];
	});

	async function startSimulation() {
		starting = true;
		startError = null;
		try {
			realtime.status = await updateSimulator({ running: true, scenario: 'Clean air' });
		} catch (err) {
			startError = err instanceof Error ? err.message : 'Could not start the simulator';
		} finally {
			starting = false;
		}
	}
</script>

<svelte:head>
	<title>Airami — Realtime Indoor Smoke Monitor</title>
</svelte:head>

<div class="flex flex-col gap-5">
	<div class="flex flex-wrap items-end justify-between gap-x-4 gap-y-3">
		<div>
			<h1 class="page-title">Overview</h1>
			<TelemetryStatus />
		</div>
		<div class="flex gap-2 max-sm:w-full max-sm:*:flex-1">
			<a href="/history" class="btn btn-pill">View history</a>
			<a href="/live" class="btn btn-pill btn-primary">Open live monitor <Icon name="arrow" class="h-3.5 w-3.5" /></a>
		</div>
	</div>

	{#if realtime.status && !latest}
		<section class="card flex flex-wrap items-center justify-between gap-4 p-5">
			<div>
				<h2 class="text-sm font-semibold">No readings yet</h2>
				<p class="mt-0.5 text-xs text-[var(--muted)]">
					Power on the ESP32, or start the simulator to see the dashboard with virtual data.
				</p>
				{#if startError}
					<p class="mt-2 text-xs text-[var(--led-bahaya-text)]" role="alert">{startError}</p>
				{/if}
			</div>
			<button type="button" onclick={startSimulation} disabled={starting || !realtime.connected} class="btn btn-pill btn-primary">
				{starting ? 'Starting…' : 'Start simulation'}
			</button>
		</section>
	{:else if latest && realtime.isOffline}
		<p class="notice tone-beresiko">
			{latest.source === 'sim' ? 'Simulation' : 'ESP32'} offline. These are the last readings it sent, {formatDuration(realtime.ageSec ?? 0)} ago.
		</p>
	{/if}

	<div class="bento">
		<article class="kpi card flex flex-col">
			<div class="flex items-center justify-between gap-2">
				<h2 class="text-xs font-medium text-[var(--muted)]">Gas score · SG</h2>
				{#if latest?.prediction}
					<span class="pill {LABEL_TONE[latest.prediction]}">
						{latest.prediction}{latest.confidence != null ? ` · ${formatPercent(latest.confidence)}` : ''}
					</span>
				{:else}
					<span class="pill">No prediction</span>
				{/if}
			</div>
			<p class="mt-1.5 text-4xl leading-tight font-medium tracking-tight tabular-nums sm:text-[40px]">
				{latest?.sg != null ? Math.round(latest.sg) : '–'}<span class="ml-1 text-sm font-normal tracking-normal text-[var(--muted)]">/ 100</span>
			</p>
			<p class="text-xs text-[var(--muted)]">
				{trendText(recent, 'sg')} · MQ-2 {latest?.mq2 != null ? Math.round(latest.mq2) : '–'}
			</p>
			<div class="mt-auto pt-2.5">
				<TrendLine points={sgTrend} height={64} minSpan={10} label="Gas score over the last 10 minutes" />
			</div>
		</article>

		<article class="mix card @container">
			<h2 class="text-xs font-medium text-[var(--muted)]">Condition mix · 10 min</h2>
			<ConditionDonut counts={mix} />
		</article>

		<article class="temperature card">
			<div class="flex items-start justify-between gap-2">
				<div>
					<h2 class="text-xs font-medium text-[var(--muted)]">Temperature</h2>
					<p class="text-[11.5px] text-[var(--muted)]">
						Last 10 minutes{latest?.humidity != null ? ` · ${Math.round(latest.humidity)} % RH` : ''}
					</p>
				</div>
				<p class="text-[22px] leading-tight font-medium tracking-tight tabular-nums">
					{#if latest?.temperature != null}
						{latest.temperature.toFixed(1)}<span class="ml-0.5 text-sm font-normal text-[var(--muted)]">°C</span>
					{:else}
						–
					{/if}
				</p>
			</div>
			<div class="mt-2.5">
				<TrendLine points={temperatureTrend} height={150} minSpan={1} area label="Temperature over the last 10 minutes" />
			</div>
		</article>

		<div class="minis">
			<article class="mini card">
				<h2 class="text-xs font-medium text-[var(--muted)]">Confidence</h2>
				<p class="text-[11.5px] text-[var(--muted)]">
					{latest?.inference === 'edge' ? 'Edge classifier' : latest?.inference ? 'ML sidecar' : 'No classifier'}
				</p>
				<div class="relative mx-auto my-auto h-[92px] w-[92px]">
					<svg viewBox="0 0 100 100" class="h-full w-full -rotate-90" aria-hidden="true">
						<circle cx="50" cy="50" r="40" fill="none" stroke="var(--line)" stroke-width="11" />
						{#if latest?.confidence != null}
							<circle
								cx="50"
								cy="50"
								r="40"
								fill="none"
								stroke="#3b82f6"
								stroke-width="11"
								stroke-linecap="round"
								pathLength="100"
								stroke-dasharray="{latest.confidence * 100} 100"
							/>
						{/if}
					</svg>
					<div class="absolute inset-0 grid place-content-center text-center">
						<span class="text-lg leading-tight font-semibold">{latest?.confidence != null ? formatPercent(latest.confidence) : '–'}</span>
						<span class="text-[9.5px] font-semibold tracking-wide text-[var(--muted)]">{latest?.prediction ?? ''}</span>
					</div>
				</div>
			</article>

			<article class="mini card">
				<h2 class="text-xs font-medium text-[var(--muted)]">Realtime SG</h2>
				<p class="text-[11.5px] text-[var(--muted)]">Average per minute</p>
				<div
					class="bars"
					role="img"
					aria-label="Average gas score per minute, oldest first: {minutes.map((m) => (m.value == null ? 'no data' : Math.round(m.value))).join(', ')}"
				>
					{#each minutes as m, i (i)}
						<span
							class={{ empty: m.value == null }}
							style="height: {m.value == null ? 5 : Math.max(5, (m.value / minutesMax) * 100)}%"
							title={m.value == null ? 'No data' : `${formatClock(m.ts)} · SG ${Math.round(m.value)}`}
						></span>
					{/each}
				</div>
			</article>

			<article class="mini card">
				<h2 class="text-xs font-medium text-[var(--muted)]">ESP32 link</h2>
				<p class="text-[11.5px] text-[var(--muted)]">MQTT over TLS</p>
				<div class="orb {link.online ? 'orb-blue' : ''}"><Icon name="wifi" class="h-4 w-4" /></div>
				<p class="text-center text-[11.5px] text-[var(--muted)]">
					<span class="font-semibold {link.online ? 'text-[var(--led-aman-text)]' : ''}">{link.text}</span>{link.detail ? ` · ${link.detail}` : ''}
				</p>
			</article>

			<article class="mini card">
				<h2 class="text-xs font-medium text-[var(--muted)]">Device control</h2>
				<p class="text-[11.5px] text-[var(--muted)]">{control.hint}</p>
				<div class="orb orb-violet"><Icon name={control.icon} class="h-4 w-4" /></div>
				<p class="text-center text-[11.5px] font-semibold text-[var(--accent-text)]">{control.text}</p>
			</article>
		</div>

		<article class="device card">
			<div class="flex items-center justify-between gap-2">
				<h2 class="text-sm font-semibold">Device state</h2>
				<a href="/live" class="text-xs font-medium text-[var(--accent-text)] underline underline-offset-3">Open live</a>
			</div>
			<ul class="mt-2 divide-y divide-[var(--line)] text-[13px]">
				{#each deviceChecks as check (check.label)}
					<li class="flex items-center gap-2.5 py-2.5">
						<span class={['check', { on: check.on }]} aria-hidden="true">
							{#if check.on}<Icon name="check" class="h-2.5 w-2.5 [stroke-width:3.5]" />{/if}
						</span>
						{check.label}
						<span class="pill ml-auto {check.tone}">{check.value ?? '–'}</span>
					</li>
				{/each}
			</ul>
		</article>

		<article class="forecast card @container flex flex-col">
			<div class="flex items-center justify-between gap-2">
				<h2 class="text-sm font-semibold">Forecast · in 5 minutes</h2>
				{#if forecast}
					<span class="tabular text-[11.5px] text-[var(--muted)]">Target {formatClock(forecast.at_ts)}</span>
				{/if}
			</div>
			{#if forecast}
				<div class="my-auto">
					<ForecastPie probabilities={forecast.probabilities} />
				</div>
				<p class="notice {forecast.label === 'AMAN' ? '' : LABEL_TONE[forecast.label]}">
					{worsens ? 'Projected to worsen to' : 'Expected condition:'}
					<strong class="font-semibold">{forecast.label}</strong>
					(SG ≈ {Math.round(forecast.values.sg)}, {forecast.values.temperature.toFixed(1)}&nbsp;°C).
				</p>
			{:else}
				<p class="m-auto max-w-[38ch] py-8 text-center text-xs leading-relaxed text-[var(--muted)]">
					Needs the Python ML sidecar online and at least 2 minutes of continuous readings from the same source.
				</p>
			{/if}
		</article>
	</div>

	<section class="card flex items-center gap-2.5 rounded-full p-[7px]" aria-label="Recent events">
		<h2 class="shrink-0 rounded-full border border-[var(--glass-border)] bg-[var(--glass-hi)] px-4 py-2 text-[13px] font-medium whitespace-nowrap shadow-sm">
			Recent events
		</h2>
		{#if events.length > 0}
			<ul class="flex min-w-0 flex-1 gap-2.5 overflow-x-auto rounded-full [scrollbar-width:none]">
				{#each events as event (event.ts)}
					<li class="well flex shrink-0 items-center gap-2.5 rounded-full py-1 pr-3.5 pl-1 text-[13px] whitespace-nowrap">
						<time class="time tabular {event.tone}">{formatClock(event.ts)}</time>
						{event.text}
					</li>
				{/each}
			</ul>
		{:else}
			<p class="min-w-0 truncate pr-4 text-[13px] text-[var(--muted)]">No changes in the last 10 min</p>
		{/if}
	</section>
</div>

<style>
	.bento {
		display: grid;
		gap: 1rem;
		grid-template-columns: minmax(0, 1fr);
	}
	.minis {
		display: grid;
		gap: 1rem;
		grid-template-columns: repeat(2, minmax(0, 1fr));
	}
	@media (min-width: 768px) {
		.bento {
			grid-template-columns: repeat(2, minmax(0, 1fr));
		}
		.temperature,
		.minis {
			grid-column: span 2;
		}
		.minis {
			grid-template-columns: repeat(4, minmax(0, 1fr));
		}
	}
	@media (min-width: 1280px) {
		.bento {
			grid-template-columns: repeat(12, minmax(0, 1fr));
		}
		.kpi,
		.minis {
			grid-column: span 4;
		}
		.mix,
		.device {
			grid-column: span 3;
		}
		.temperature,
		.forecast {
			grid-column: span 5;
		}
		.minis {
			grid-template-columns: repeat(2, minmax(0, 1fr));
		}
	}

	.mini {
		display: flex;
		flex-direction: column;
		min-height: 176px;
	}
	.bars {
		display: flex;
		flex: 1;
		align-items: flex-end;
		gap: 6px;
		min-height: 64px;
		margin: 14px 4px 4px;
	}
	.bars span {
		flex: 1;
		border-radius: 6px 6px 4px 4px;
		background: linear-gradient(180deg, #a78bfa, #7c3aed);
		transition: height 0.3s;
	}
	.bars .empty {
		background: var(--line);
	}
	.orb {
		display: grid;
		place-items: center;
		width: 58px;
		height: 58px;
		margin: auto;
		border: 1px solid var(--glass-border);
		border-radius: 50%;
		background: var(--knob);
		color: var(--muted);
	}
	.orb-blue,
	.orb-violet {
		border-color: transparent;
		color: #fff;
	}
	.orb-blue {
		background: radial-gradient(circle at 35% 30%, #e0f2fe 0%, #38bdf8 42%, #2563eb 100%);
		box-shadow: 0 0 26px 6px rgba(56, 189, 248, 0.45);
	}
	.orb-violet {
		background: radial-gradient(circle at 35% 30%, #fae8ff 0%, #c084fc 42%, #7c3aed 100%);
		box-shadow: 0 0 26px 6px rgba(192, 132, 252, 0.45);
	}

	.check {
		display: grid;
		flex-shrink: 0;
		place-items: center;
		width: 16px;
		height: 16px;
		border: 1.5px solid color-mix(in srgb, var(--muted) 70%, transparent);
		border-radius: 5px;
		color: #fff;
	}
	.check.on {
		border-color: transparent;
		background: var(--accent-fill);
	}

	.time {
		padding: 4px 10px;
		border-radius: 999px;
		background: linear-gradient(135deg, #3f7df2, #2563eb);
		font-size: 11px;
		font-weight: 500;
		color: #fff;
	}
	.time.tone-aman {
		background: linear-gradient(135deg, #1a8a48, #15803d);
	}
	.time.tone-beresiko {
		background: linear-gradient(135deg, #cb570c, #b8400a);
	}
	.time.tone-bahaya {
		background: linear-gradient(135deg, #e0315a, #be123c);
	}
	.time.tone-accent {
		background: linear-gradient(135deg, #8f5cf0, #7c3aed);
	}
</style>
