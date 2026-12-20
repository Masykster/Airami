<script lang="ts">
	import '../app.css';
	import { onDestroy, onMount } from 'svelte';
	import { page } from '$app/state';
	import { realtime } from '$lib/realtime.svelte';
	import { updateSimulator } from '$lib/api';

	let { children } = $props();
	let isDark = $state(true);
	let simBusy = $state(false);
	let simError = $state<string | null>(null);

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
		realtime.start();
		if ('serviceWorker' in navigator) {
			navigator.serviceWorker.register('/sw.js').catch(() => {});
		}
	});

	onDestroy(() => {
		realtime.stop();
	});

	const navLinks = [
		{ href: '/', label: 'Overview' },
		{ href: '/live', label: 'Live' },
		{ href: '/history', label: 'History' },
		{ href: '/admin/dataset', label: 'Dataset' },
		{ href: '/admin/model', label: 'Model' },
		{ href: '/assistant', label: 'Assistant' }
	];

	function isActive(href: string, pathname: string): boolean {
		if (href === '/') return pathname === '/';
		return pathname.startsWith(href);
	}
</script>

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

				<nav class="hidden items-center gap-1 sm:flex" aria-label="Primary navigation">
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

	<main class="mx-auto w-full max-w-[1320px] flex-1 px-4 pt-6 pb-20 sm:px-6 sm:pb-12">
		{@render children()}
	</main>

	<footer class="hidden border-t border-[var(--border)] py-5 text-xs text-[var(--muted)] sm:block">
		<div class="mx-auto flex max-w-[1320px] items-center justify-between px-6">
			<span>Airami v3 · ESP32 Edge ML + Rust Axum WebSocket + Python scikit-learn</span>
			<span class="tabular">
				MQTT: {realtime.status?.mqtt_connected ? 'Connected' : realtime.status?.mqtt_configured ? 'Disconnected' : 'Unconfigured'}
				· ML: {realtime.status?.ml_online ? 'Online' : 'Offline'}
			</span>
		</div>
	</footer>

	<!-- Compact mobile bottom navigation -->
	<nav
		class="fixed right-0 bottom-0 left-0 z-30 flex h-14 items-center justify-around overflow-x-auto border-t border-[var(--border)] bg-[var(--bg)]/95 px-1 backdrop-blur-md sm:hidden"
		aria-label="Mobile navigation"
	>
		{#each navLinks as link (link.href)}
			<a
				href={link.href}
				class="flex h-full shrink-0 flex-col items-center justify-center px-2.5 text-[11px] font-medium {isActive(link.href, page.url.pathname)
					? 'text-[var(--accent-text)]'
					: 'text-[var(--muted)]'}"
			>
				{link.label}
			</a>
		{/each}
	</nav>
</div>
