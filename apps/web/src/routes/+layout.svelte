<script lang="ts">
	import '../app.css';
	import { onDestroy, onMount } from 'svelte';
	import { page } from '$app/state';
	import { realtime } from '$lib/realtime.svelte';
	import { updateSimulator } from '$lib/api';
	import {
		DEFAULT_CLOUD_API,
		getApiBase,
		isTauri,
		normalizeServerUrl,
		setSavedServerUrl
	} from '$lib/platform';
	import {
		checkAlertPermission,
		getAlertsEnabled,
		requestAlertPermission,
		sendTestAlert,
		setAlertsEnabled,
		type AlertPermission
	} from '$lib/alerts';

	let { children } = $props();
	let isDark = $state(true);
	let simBusy = $state(false);
	let simError = $state<string | null>(null);
	let tauriApp = $state(false);
	let showServerDialog = $state(false);
	let serverInput = $state(DEFAULT_CLOUD_API);
	let serverError = $state<string | null>(null);
	let alertsEnabled = $state(true);
	let alertPermission = $state<AlertPermission>('default');
	let alertNotice = $state<string | null>(null);

	async function openServerSettings() {
		serverInput = getApiBase() || DEFAULT_CLOUD_API;
		serverError = null;
		alertNotice = null;
		alertsEnabled = getAlertsEnabled();
		alertPermission = await checkAlertPermission();
		showServerDialog = true;
	}

	function applyServer(raw: string) {
		const normalized = normalizeServerUrl(raw);
		if (!normalized) {
			serverError = 'Enter a valid http:// or https:// server URL.';
			return;
		}
		setSavedServerUrl(normalized);
		serverError = null;
		showServerDialog = false;
		realtime.reconnect(true);
	}

	async function toggleAlerts(checked: boolean) {
		alertsEnabled = checked;
		setAlertsEnabled(checked);
		alertNotice = null;
		if (checked) {
			alertPermission = await requestAlertPermission();
			if (alertPermission === 'denied') {
				alertNotice = 'Notifications blocked by OS settings.';
			}
		}
	}

	async function handleRequestPerm() {
		alertPermission = await requestAlertPermission();
		alertNotice =
			alertPermission === 'granted'
				? 'Notification permission granted.'
				: 'Permission not granted. Check OS app settings.';
	}

	async function handleTestAlert() {
		alertNotice = null;
		const ok = await sendTestAlert();
		alertPermission = await checkAlertPermission();
		alertNotice = ok ? 'Test notification sent.' : 'Could not send alert — grant permission first.';
	}

	function toggleTheme() {
		isDark = !isDark;
		document.documentElement.classList.toggle('dark', isDark);
		try {
			localStorage.setItem('airami-theme', isDark ? 'dark' : 'light');
		} catch {}
	}

	async function toggleSim() {
		if (simBusy) return;
		simBusy = true;
		simError = null;
		try {
			const next = !(realtime.status?.simulator_running ?? false);
			realtime.status = await updateSimulator({ running: next });
		} catch (err) {
			simError = err instanceof Error ? err.message : 'Simulator error';
		} finally {
			simBusy = false;
		}
	}

	onMount(() => {
		isDark = document.documentElement.classList.contains('dark');
		tauriApp = isTauri();
		realtime.start();
		if (tauriApp) {
			alertsEnabled = getAlertsEnabled();
			checkAlertPermission().then((perm) => {
				alertPermission = perm;
			});
		} else if ('serviceWorker' in navigator) {
			navigator.serviceWorker.register('/sw.js').catch(() => {});
		}
	});

	onDestroy(() => {
		realtime.stop();
	});

	type NavLink = { href: string; label: string; hint?: string; icon: string[] };

	// Primary destinations get a slot in the mobile tab bar; admin tools live under "More".
	const primaryLinks: NavLink[] = [
		{ href: '/', label: 'Overview', icon: ['m3 9 9-7 9 7v11a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z', 'M9 22V12h6v10'] },
		{ href: '/live', label: 'Live', icon: ['M22 12h-4l-3 9L9 3l-3 9H2'] },
		{ href: '/history', label: 'History', icon: ['M3 3v18h18', 'm19 9-5 5-4-4-3 3'] },
		{
			href: '/assistant',
			label: 'Assistant',
			icon: ['M21 15a2 2 0 0 1-2 2H7l-4 4V5a2 2 0 0 1 2-2h14a2 2 0 0 1 2 2z']
		}
	];
	const secondaryLinks: NavLink[] = [
		{
			href: '/admin/dataset',
			label: 'Dataset',
			hint: 'Label & record device readings',
			icon: [
				'M3 5c0 1.66 4 3 9 3s9-1.34 9-3-4-3-9-3-9 1.34-9 3',
				'M3 5v14c0 1.66 4 3 9 3s9-1.34 9-3V5',
				'M3 12c0 1.66 4 3 9 3s9-1.34 9-3'
			]
		},
		{
			href: '/admin/model',
			label: 'Model',
			hint: 'Train, evaluate & export edge model',
			icon: ['M9 9h6v6H9z', 'M5 5h14v14H5z', 'M9 2v3M15 2v3M9 19v3M15 19v3M2 9h3M2 15h3M19 9h3M19 15h3']
		}
	];
	// Desktop order matches the previous header layout.
	const navLinks: NavLink[] = [...primaryLinks.slice(0, 3), ...secondaryLinks, primaryLinks[3]];

	let moreOpen = $state(false);
	const moreActive = $derived(secondaryLinks.some((l) => isActive(l.href, page.url.pathname)));

	// Close the sheet whenever the route changes.
	$effect(() => {
		page.url.pathname;
		moreOpen = false;
	});

	function onKeydown(e: KeyboardEvent) {
		if (e.key === 'Escape') moreOpen = false;
	}

	function isTabActive(href: string): boolean {
		return !moreOpen && isActive(href, page.url.pathname);
	}

	function isActive(href: string, pathname: string): boolean {
		if (href === '/') return pathname === '/';
		return pathname.startsWith(href);
	}
</script>

<svelte:window onkeydown={onKeydown} />

{#snippet navIcon(paths: string[])}
	<svg class="h-5 w-5" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">
		{#each paths as d (d)}<path {d} />{/each}
	</svg>
{/snippet}

<div class="flex min-h-[100dvh] flex-col">
	<header
		class="sticky top-0 z-30 border-b border-[var(--border)] bg-[var(--bg)]/90 backdrop-blur-md"
	>
		<div class="mx-auto flex h-14 max-w-[1320px] items-center justify-between gap-4 px-4 sm:px-6">
			<div class="flex items-center gap-6">
				<a href="/" class="flex items-center gap-2.5 text-[var(--fg)] no-underline">
					<span class="flex h-7 w-7 items-center justify-center rounded-lg border border-[var(--border)] bg-[var(--surface-2)]">
						<svg class="h-4 w-4" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
							<path d="M4 10h11a3 3 0 1 0-2.8-4" stroke="var(--accent)" />
							<path d="M4 15h15a3 3 0 1 1-2.8 4" />
						</svg>
					</span>
					<span class="text-sm font-semibold tracking-tight">Airami</span>
					<span class="hidden rounded border border-[var(--border)] bg-[var(--surface-2)] px-1.5 py-0.5 font-mono text-[10px] text-[var(--muted)] sm:inline">
						v3
					</span>
				</a>

				<nav class="hidden items-center gap-1 lg:flex" aria-label="Primary navigation">
					{#each navLinks as link (link.href)}
						<a
							href={link.href}
							class="rounded-md px-3 py-1.5 text-sm font-medium transition-colors {isActive(link.href, page.url.pathname)
								? 'bg-[var(--surface-2)] text-[var(--fg)]'
								: 'text-[var(--muted)] hover:bg-[var(--surface-2)]/60 hover:text-[var(--fg)]'}"
						>
							{link.label}
						</a>
					{/each}
				</nav>
			</div>

			<div class="flex items-center gap-2 sm:gap-3">
				{#if realtime.status?.recording_label}
					<a
						href="/admin/dataset"
						class="inline-flex items-center gap-1.5 rounded-full border border-[var(--led-bahaya)]/50 bg-[var(--led-bahaya)]/15 px-2.5 py-1 text-[11px] font-medium text-[var(--led-bahaya-text)]"
					>
						<span class="h-1.5 w-1.5 rounded-full bg-[var(--led-bahaya)]"></span>
						<span>REC {realtime.status.recording_label}</span>
					</a>
				{/if}

				<div
					class="hidden items-center gap-2 rounded-full border border-[var(--border)] bg-[var(--surface)] px-2.5 py-1 text-[11px] text-[var(--muted)] md:flex"
					title="Realtime WebSocket push status"
				>
					<span
						class="h-1.5 w-1.5 rounded-full"
						style="background-color: {realtime.connected ? 'var(--led-aman)' : 'var(--led-beresiko)'}"
					></span>
					<span class="font-medium text-[var(--fg)]">
						{realtime.connected ? 'WS Live' : realtime.reconnecting ? 'Reconnecting' : 'Connecting'}
					</span>
					{#if realtime.latencyMs !== null && realtime.connected}
						<span class="tabular border-l border-[var(--border)] pl-2">{realtime.latencyMs}ms</span>
					{/if}
				</div>

				<button
					type="button"
					onclick={toggleSim}
					disabled={simBusy || !realtime.connected}
					class="cursor-pointer rounded-lg border px-2.5 py-1.5 text-xs font-medium transition active:scale-[0.98] disabled:cursor-not-allowed disabled:opacity-50 {realtime.status?.simulator_running
						? 'border-[var(--accent)] bg-[var(--accent)]/15 text-[var(--accent-text)]'
						: 'border-[var(--border)] bg-[var(--surface)] text-[var(--fg)] hover:bg-[var(--surface-2)]'}"
				>
					{realtime.status?.simulator_running ? 'Sim: On' : 'Sim: Off'}
				</button>

				{#if tauriApp}
					<button
						type="button"
						onclick={openServerSettings}
						aria-label="App settings"
						title="Server & alerts"
						class="flex h-8 w-8 cursor-pointer items-center justify-center rounded-lg border border-[var(--border)] bg-[var(--surface)] text-[var(--muted)] transition hover:bg-[var(--surface-2)] hover:text-[var(--fg)] active:scale-[0.98]"
					>
						<svg class="h-4 w-4" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round">
							<circle cx="12" cy="12" r="3" />
							<path d="M19.4 15a1.65 1.65 0 0 0 .33 1.82l.06.06a2 2 0 1 1-2.83 2.83l-.06-.06a1.65 1.65 0 0 0-1.82-.33 1.65 1.65 0 0 0-1 1.51V21a2 2 0 1 1-4 0v-.09A1.65 1.65 0 0 0 9 19.4a1.65 1.65 0 0 0-1.82.33l-.06.06a2 2 0 1 1-2.83-2.83l.06-.06a1.65 1.65 0 0 0 .33-1.82 1.65 1.65 0 0 0-1.51-1H3a2 2 0 1 1 0-4h.09A1.65 1.65 0 0 0 4.6 9a1.65 1.65 0 0 0-.33-1.82l-.06-.06a2 2 0 1 1 2.83-2.83l.06.06a1.65 1.65 0 0 0 1.82.33H9a1.65 1.65 0 0 0 1-1.51V3a2 2 0 1 1 4 0v.09a1.65 1.65 0 0 0 1 1.51 1.65 1.65 0 0 0 1.82-.33l.06-.06a2 2 0 1 1 2.83 2.83l-.06.06a1.65 1.65 0 0 0-.33 1.82V9c.26.6.77 1.02 1.51 1H21a2 2 0 1 1 0 4h-.09a1.65 1.65 0 0 0-1.51 1z" />
						</svg>
					</button>
				{/if}

				<button
					type="button"
					onclick={toggleTheme}
					aria-label="Toggle color theme"
					class="flex h-8 w-8 cursor-pointer items-center justify-center rounded-lg border border-[var(--border)] bg-[var(--surface)] text-[var(--muted)] transition hover:bg-[var(--surface-2)] hover:text-[var(--fg)] active:scale-[0.98]"
				>
					{#if isDark}
						<svg class="h-4 w-4" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round">
							<circle cx="12" cy="12" r="4" />
							<path d="M12 2v2M12 20v2M4.93 4.93l1.41 1.41M17.66 17.66l1.41 1.41M2 12h2M20 12h2M6.34 17.66l-1.41 1.41M19.07 4.93l-1.41 1.41" />
						</svg>
					{:else}
						<svg class="h-4 w-4" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round">
							<path d="M21 12.79A9 9 0 1 1 11.21 3a7 7 0 0 0 9.79 9.79z" />
						</svg>
					{/if}
				</button>
			</div>
		</div>
	</header>

	{#if simError}
		<div class="mx-auto mt-3 w-full max-w-[1320px] px-4 sm:px-6">
			<div class="rounded-lg border border-[var(--led-bahaya)]/40 bg-[var(--led-bahaya)]/10 px-3 py-2 text-xs text-[var(--led-bahaya-text)]">
				{simError}
			</div>
		</div>
	{/if}

	<main class="mx-auto w-full max-w-[1320px] flex-1 px-4 pt-6 pb-[calc(5.5rem+env(safe-area-inset-bottom))] sm:px-6 lg:pb-12">
		{@render children()}
	</main>

	<footer class="hidden border-t border-[var(--border)] py-5 text-xs text-[var(--muted)] lg:block">
		<div class="mx-auto flex max-w-[1320px] items-center justify-between px-6">
			<span>Airami v3 · ESP32 Edge ML + Rust Axum WebSocket + Python scikit-learn</span>
			<span class="flex items-center gap-3 tabular">
				<span>
					MQTT: {realtime.status?.mqtt_connected ? 'Connected' : realtime.status?.mqtt_configured ? 'Disconnected' : 'Unconfigured'}
					· ML: {realtime.status?.ml_online ? 'Online' : 'Offline'}
				</span>
				{#if tauriApp}
					<button
						type="button"
						onclick={openServerSettings}
						class="cursor-pointer rounded border border-[var(--border)] bg-[var(--surface)] px-2 py-0.5 text-[11px] font-medium text-[var(--fg)] transition hover:bg-[var(--surface-2)]"
					>
						Settings
					</button>
				{/if}
			</span>
		</div>
	</footer>

	{#if showServerDialog}
		<div class="fixed inset-0 z-50 flex items-center justify-center bg-black/55 p-4">
			<div class="w-full max-w-md rounded-xl border border-[var(--border)] bg-[var(--surface)] p-5 shadow-2xl">
				<h2 class="text-sm font-semibold text-[var(--fg)]">Airami App Settings</h2>
				<p class="mt-1 text-xs text-[var(--muted)]">
					Configure backend URL and local notifications on this device.
				</p>

				<div class="mt-4 border-b border-[var(--border)] pb-4">
					<h3 class="text-xs font-medium text-[var(--fg)]">Notifications (BERESIKO / BAHAYA)</h3>
					<p class="mt-0.5 text-[11px] text-[var(--muted)]">
						Permission: <span class="font-mono text-[var(--fg)]">{alertPermission}</span> · Local alerts fire while the app is running (60s cooldown per level).
					</p>
					<div class="mt-2.5 flex flex-wrap items-center gap-3">
						<label class="flex cursor-pointer items-center gap-2 text-xs text-[var(--fg)]">
							<input
								type="checkbox"
								checked={alertsEnabled}
								onchange={(e) => toggleAlerts((e.currentTarget as HTMLInputElement).checked)}
								class="accent-[var(--accent)]"
							/>
							<span>Enable alerts</span>
						</label>
						{#if alertPermission !== 'granted'}
							<button
								type="button"
								onclick={handleRequestPerm}
								class="cursor-pointer rounded-lg border border-[var(--border)] bg-[var(--surface-2)] px-2.5 py-1 text-xs font-medium text-[var(--fg)] hover:bg-[var(--border)]"
							>
								Allow
							</button>
						{/if}
						<button
							type="button"
							onclick={handleTestAlert}
							class="cursor-pointer rounded-lg border border-[var(--border)] bg-[var(--surface-2)] px-2.5 py-1 text-xs font-medium text-[var(--fg)] hover:bg-[var(--border)]"
						>
							Test alert
						</button>
					</div>
					{#if alertNotice}
						<p class="mt-2 text-[11px] text-[var(--accent-text)]">{alertNotice}</p>
					{/if}
				</div>

				<div class="mt-4">
					<h3 class="text-xs font-medium text-[var(--fg)]">Backend Server</h3>
					<div class="mt-2 flex flex-wrap gap-2">
						<button
							type="button"
							onclick={() => applyServer(DEFAULT_CLOUD_API)}
							class="cursor-pointer rounded-lg border border-[var(--border)] bg-[var(--surface-2)] px-2.5 py-1.5 text-xs font-medium text-[var(--fg)] hover:bg-[var(--border)]"
						>
							Cloud (Fly.io)
						</button>
						<button
							type="button"
							onclick={() => applyServer('http://127.0.0.1:8080')}
							class="cursor-pointer rounded-lg border border-[var(--border)] bg-[var(--surface-2)] px-2.5 py-1.5 text-xs font-medium text-[var(--fg)] hover:bg-[var(--border)]"
						>
							Local (127.0.0.1:8080)
						</button>
					</div>
					<form
						class="mt-3 flex flex-col gap-3"
						onsubmit={(e) => {
							e.preventDefault();
							applyServer(serverInput);
						}}
					>
						<input
							type="url"
							bind:value={serverInput}
							placeholder="https://airami-web.fly.dev"
							class="w-full rounded-lg border border-[var(--border)] bg-[var(--bg)] px-3 py-2 font-mono text-xs text-[var(--fg)] outline-none focus:border-[var(--accent)]"
						/>
						{#if serverError}
							<p class="text-xs text-[var(--led-bahaya-text)]">{serverError}</p>
						{/if}
						<div class="flex justify-end gap-2">
							<button
								type="button"
								onclick={() => (showServerDialog = false)}
								class="cursor-pointer rounded-lg border border-[var(--border)] px-3 py-1.5 text-xs text-[var(--muted)] hover:text-[var(--fg)]"
							>
								Close
							</button>
							<button
								type="submit"
								class="cursor-pointer rounded-lg bg-[var(--accent)] px-3 py-1.5 text-xs font-medium text-white hover:opacity-90"
							>
								Connect
							</button>
						</div>
					</form>
				</div>
			</div>
		</div>
	{/if}

	<!-- "More" sheet: admin tools + connection status (footer is hidden below lg) -->
	{#if moreOpen}
		<button
			type="button"
			class="fixed inset-0 z-30 cursor-default bg-black/50 lg:hidden"
			aria-label="Close menu"
			onclick={() => (moreOpen = false)}
		></button>
		<div
			id="more-sheet"
			class="fixed right-0 left-0 z-40 rounded-t-2xl border-t border-[var(--border)] bg-[var(--surface)] px-4 pt-3 pb-4 lg:hidden"
			style="bottom: calc(3.75rem + env(safe-area-inset-bottom))"
			role="dialog"
			aria-label="More"
		>
			<div class="mx-auto max-w-md">
				<p class="px-1 pb-2 text-[11px] font-medium text-[var(--muted)]">Admin tools</p>
				<div class="flex flex-col gap-1">
					{#each secondaryLinks as link (link.href)}
						<a
							href={link.href}
							class="flex items-center gap-3 rounded-xl px-3 py-2.5 no-underline transition-colors {isActive(link.href, page.url.pathname)
								? 'bg-[var(--surface-2)] text-[var(--fg)]'
								: 'text-[var(--fg)] hover:bg-[var(--surface-2)]/60'}"
						>
							<span class="flex h-9 w-9 shrink-0 items-center justify-center rounded-lg border border-[var(--border)] bg-[var(--bg)] {isActive(link.href, page.url.pathname) ? 'text-[var(--accent-text)]' : 'text-[var(--muted)]'}">
								{@render navIcon(link.icon)}
							</span>
							<span class="flex min-w-0 flex-col">
								<span class="text-sm font-medium">{link.label}</span>
								<span class="truncate text-xs text-[var(--muted)]">{link.hint}</span>
							</span>
						</a>
					{/each}
				</div>

				<div class="mt-3 grid grid-cols-3 gap-2 border-t border-[var(--border)] pt-3 text-[11px]">
					{#each [
						{ label: 'WebSocket', ok: realtime.connected, text: realtime.connected ? (realtime.latencyMs !== null ? `${realtime.latencyMs}ms` : 'Live') : realtime.reconnecting ? 'Reconnecting' : 'Connecting' },
						{ label: 'MQTT', ok: !!realtime.status?.mqtt_connected, text: realtime.status?.mqtt_connected ? 'Connected' : realtime.status?.mqtt_configured ? 'Disconnected' : 'Unconfigured' },
						{ label: 'ML', ok: !!realtime.status?.ml_online, text: realtime.status?.ml_online ? 'Online' : 'Offline' }
					] as s (s.label)}
						<div class="rounded-lg border border-[var(--border)] bg-[var(--bg)] px-2.5 py-2">
							<div class="text-[var(--muted)]">{s.label}</div>
							<div class="mt-0.5 flex items-center gap-1.5 font-medium text-[var(--fg)]">
								<span class="h-1.5 w-1.5 shrink-0 rounded-full" style="background-color: {s.ok ? 'var(--led-aman)' : 'var(--led-beresiko)'}"></span>
								<span class="tabular truncate">{s.text}</span>
							</div>
						</div>
					{/each}
				</div>
			</div>
		</div>
	{/if}

	<!-- Mobile / tablet tab bar: 4 primary destinations + More -->
	<nav
		class="fixed right-0 bottom-0 left-0 z-40 border-t border-[var(--border)] bg-[var(--bg)]/95 pb-[env(safe-area-inset-bottom)] backdrop-blur-md lg:hidden"
		aria-label="Mobile navigation"
	>
		<div class="mx-auto grid h-15 max-w-md grid-cols-5">
			{#each primaryLinks as link (link.href)}
				<a
					href={link.href}
					aria-current={isTabActive(link.href) ? 'page' : undefined}
					class="flex flex-col items-center justify-center gap-1 text-[10.5px] font-medium no-underline transition-colors {isTabActive(link.href)
						? 'text-[var(--accent-text)]'
						: 'text-[var(--muted)] hover:text-[var(--fg)]'}"
				>
					{@render navIcon(link.icon)}
					<span>{link.label}</span>
				</a>
			{/each}
			<button
				type="button"
				onclick={() => (moreOpen = !moreOpen)}
				aria-expanded={moreOpen}
				aria-controls="more-sheet"
				class="flex cursor-pointer flex-col items-center justify-center gap-1 text-[10.5px] font-medium transition-colors {moreOpen || moreActive
					? 'text-[var(--accent-text)]'
					: 'text-[var(--muted)] hover:text-[var(--fg)]'}"
			>
				{@render navIcon(['M3 3h7v7H3z', 'M14 3h7v7h-7z', 'M14 14h7v7h-7z', 'M3 14h7v7H3z'])}
				<span>More</span>
			</button>
		</div>
	</nav>
</div>
