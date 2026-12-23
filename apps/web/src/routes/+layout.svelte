<script lang="ts">
	import '../app.css';
	import { onDestroy, onMount } from 'svelte';
	import { page } from '$app/state';
	import { updateSimulator } from '$lib/api';
	import AppSettings from '$lib/components/AppSettings.svelte';
	import Icon, { type IconName } from '$lib/components/Icon.svelte';
	import { isTauri } from '$lib/platform';
	import { realtime } from '$lib/realtime.svelte';

	let { children } = $props();
	let mounted = $state(false);
	let isDark = $state(false);
	let simBusy = $state(false);
	let simError = $state<string | null>(null);
	let tauriApp = $state(false);
	let settingsOpen = $state(false);
	let moreOpen = $state(false);

	type NavLink = { href: string; label: string; hint?: string; icon: IconName };

	const overview: NavLink = { href: '/', label: 'Overview', icon: 'home' };
	const live: NavLink = { href: '/live', label: 'Live', icon: 'live' };
	const history: NavLink = { href: '/history', label: 'History', icon: 'history' };
	const assistant: NavLink = { href: '/assistant', label: 'Assistant', icon: 'chat' };
	const adminLinks: NavLink[] = [
		{ href: '/admin/dataset', label: 'Dataset', hint: 'Label & record device readings', icon: 'dataset' },
		{ href: '/admin/model', label: 'Model', hint: 'Train, evaluate & export edge model', icon: 'model' }
	];

	const sidebarGroups: Array<{ title?: string; links: NavLink[] }> = [
		{ links: [overview] },
		{ title: 'Monitor', links: [live, history] },
		{ title: 'Machine learning', links: adminLinks },
		{ title: 'Assist', links: [assistant] }
	];
	// Primary destinations get a slot in the mobile tab bar; admin tools live under "More".
	const tabLinks = [overview, live, history, assistant];

	const moreActive = $derived(moreOpen || adminLinks.some((l) => isActive(l.href)));

	const connections = $derived([
		{
			label: 'WebSocket',
			ok: realtime.connected,
			text: realtime.connected
				? realtime.latencyMs !== null
					? `${realtime.latencyMs}ms`
					: 'Live'
				: realtime.reconnecting
					? 'Reconnecting'
					: 'Connecting'
		},
		{
			label: 'MQTT',
			ok: Boolean(realtime.status?.mqtt_connected),
			text: realtime.status?.mqtt_connected
				? 'Connected'
				: realtime.status?.mqtt_configured
					? 'Disconnected'
					: 'Unconfigured'
		},
		{
			label: 'ML',
			ok: Boolean(realtime.status?.ml_online),
			text: realtime.status?.ml_online ? 'Online' : 'Offline'
		}
	]);

	// Pages are prerendered, so the time of day is only known once mounted in the visitor's browser.
	const greeting = $derived.by(() => {
		if (!mounted) return 'Welcome';
		const hour = new Date(realtime.nowSec * 1000).getHours();
		if (hour >= 4 && hour < 12) return 'Good morning';
		return hour >= 12 && hour < 18 ? 'Good afternoon' : 'Good evening';
	});

	const source = $derived.by(() => {
		const status = realtime.status;
		if (status?.simulator_running) return `Simulation · ${status.scenario}`;
		const device = status?.mqtt_topic?.split('/')[1];
		return device ? `${device} · ESP32 node` : 'ESP32 node';
	});

	function isActive(href: string): boolean {
		const { pathname } = page.url;
		return href === '/' ? pathname === '/' : pathname.startsWith(href);
	}

	function syncBrowserChrome() {
		const color = getComputedStyle(document.documentElement).getPropertyValue('--chrome').trim();
		document.querySelector('meta[name="theme-color"]')?.setAttribute('content', color);
	}

	function toggleTheme() {
		isDark = !isDark;
		document.documentElement.classList.toggle('dark', isDark);
		syncBrowserChrome();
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
		mounted = true;
		isDark = document.documentElement.classList.contains('dark');
		tauriApp = isTauri();
		syncBrowserChrome();
		realtime.start();
		if (!tauriApp && 'serviceWorker' in navigator) {
			navigator.serviceWorker.register('/sw.js').catch(() => {});
		}
	});

	onDestroy(() => {
		realtime.stop();
	});

	// Close the sheet whenever the route changes.
	$effect(() => {
		page.url.pathname;
		moreOpen = false;
	});
</script>

<svelte:window onkeydown={(e) => e.key === 'Escape' && (moreOpen = false)} />

{#snippet brand()}
	<a href="/" class="flex items-center gap-2.5">
		<span class="card grid h-8 w-8 shrink-0 place-items-center rounded-[10px] p-0">
			<svg class="h-[17px] w-[17px]" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">
				<path d="M4 10h11a3 3 0 1 0-2.8-4" stroke="var(--accent)" />
				<path d="M4 15h15a3 3 0 1 1-2.8 4" />
			</svg>
		</span>
		<span class="text-[15px] font-semibold tracking-tight max-[359px]:sr-only lg:text-[17px]">Airami</span>
	</a>
{/snippet}

{#snippet connectionDot(ok: boolean)}
	<span
		class="h-1.5 w-1.5 shrink-0 rounded-full"
		style="background-color: {ok ? 'var(--led-aman)' : 'var(--led-beresiko)'}"
	></span>
{/snippet}

<div class="min-h-dvh pb-[calc(var(--tabbar-h)+28px+env(safe-area-inset-bottom))] lg:grid lg:grid-cols-[248px_minmax(0,1fr)] lg:pb-0">
	<!-- Sidebar (desktop) -->
	<aside class="sticky top-0 hidden h-dvh flex-col gap-5 border-r border-[var(--glass-border)] bg-[var(--glass)] px-3.5 py-5 lg:flex">
		<div class="flex items-center gap-2.5 px-1.5">
			{@render brand()}
			<span class="pill tabular h-[18px] px-1.5 text-[10px] font-normal">v3</span>
		</div>

		<nav class="flex flex-1 flex-col gap-0.5 overflow-y-auto" aria-label="Primary navigation">
			{#each sidebarGroups as group (group.title)}
				{#if group.title}
					<p class="mx-3 mt-3.5 mb-1 text-[11.5px] font-medium text-[var(--muted)]">{group.title}</p>
				{/if}
				{#each group.links as link (link.href)}
					<a
						href={link.href}
						aria-current={isActive(link.href) ? 'page' : undefined}
						class="flex items-center gap-2.5 rounded-xl border px-3 py-2 text-[13.5px] font-medium transition-colors {isActive(link.href)
							? 'border-[var(--glass-border)] bg-[var(--glass-hi)] text-[var(--fg)] shadow-sm'
							: 'border-transparent text-[var(--muted)] hover:bg-[var(--well)] hover:text-[var(--fg)]'}"
					>
						<Icon name={link.icon} class="h-4 w-4 {isActive(link.href) ? 'text-[var(--accent)]' : ''}" />
						{link.label}
						{#if link.href === '/admin/model' && realtime.modelSync === 'outdated'}
							<span class="ml-auto h-2 w-2 rounded-full bg-[var(--led-bahaya)]" title="The ESP32 runs an older model">
								<span class="sr-only">The ESP32 runs an older model</span>
							</span>
						{/if}
					</a>
				{/each}
			{/each}
		</nav>

		<dl class="well flex flex-col gap-2 rounded-2xl p-3 text-xs">
			{#each connections as c (c.label)}
				<div class="flex items-center gap-2">
					{@render connectionDot(c.ok)}
					<dt class="text-[var(--muted)]">{c.label}</dt>
					<dd class="tabular ml-auto text-[11.5px] font-medium">{c.text}</dd>
				</div>
			{/each}
		</dl>
	</aside>

	<div class="flex min-w-0 flex-col">
		<header class="topbar sticky top-0 z-30 flex items-center gap-3 px-3 pb-2.5 sm:px-6 lg:px-8 lg:pb-3">
			<div class="lg:hidden">{@render brand()}</div>
			<span class="hidden h-[38px] w-[38px] shrink-0 place-items-center rounded-full text-white shadow-[var(--accent-glow)] [background:var(--accent-fill)] lg:grid">
				<Icon name="wifi" class="h-4 w-4" />
			</span>
			<div class="hidden min-w-0 lg:block">
				<p class="text-lg leading-tight font-medium tracking-tight">{greeting}</p>
				<p class="truncate text-[11.5px] text-[var(--muted)]">{source}</p>
			</div>

			<div class="ml-auto flex items-center gap-2">
				{#if realtime.status?.recording_label}
					<a
						href="/admin/dataset"
						class="pill tone-bahaya h-[34px] gap-1.5 px-3"
						aria-label="Recording {realtime.status.recording_label}, open Dataset"
					>
						<span class="h-1.5 w-1.5 rounded-full bg-[var(--led-bahaya)]"></span>
						REC <span class="max-sm:hidden">{realtime.status.recording_label}</span>
					</a>
				{/if}

				<!-- Phones find this in the More sheet, desktops in the sidebar -->
				<div class="well hidden h-[34px] items-center gap-2 rounded-full px-3 text-[11.5px] text-[var(--muted)] md:flex lg:hidden">
					{@render connectionDot(realtime.connected)}
					WebSocket <span class="tabular text-[var(--fg)]">{connections[0].text}</span>
				</div>

				<button
					type="button"
					onclick={toggleSim}
					disabled={simBusy || !realtime.connected}
					aria-pressed={realtime.status?.simulator_running ?? false}
					class="btn btn-pill {realtime.status?.simulator_running ? 'btn-primary' : ''}"
				>
					{realtime.status?.simulator_running ? 'Sim: On' : 'Sim: Off'}
				</button>

				<button
					type="button"
					onclick={toggleTheme}
					aria-label="Switch to {isDark ? 'light' : 'dark'} theme"
					class="btn btn-icon sm:w-auto sm:px-3.5"
				>
					<Icon name={isDark ? 'sun' : 'moon'} class="h-3.5 w-3.5" />
					<span class="max-sm:hidden">{isDark ? 'Light' : 'Dark'}</span>
				</button>

				{#if tauriApp}
					<button
						type="button"
						onclick={() => (settingsOpen = true)}
						aria-label="App settings"
						title="Server & alerts"
						class="btn btn-icon"
					>
						<Icon name="settings" class="h-4 w-4" />
					</button>
				{/if}
			</div>
		</header>

		<main class="mx-auto w-full max-w-[1504px] flex-1 px-3 pt-5 sm:px-6 sm:pt-6 lg:px-8 lg:pt-7 lg:pb-10">
			{#if simError}
				<p class="notice tone-bahaya mb-5" role="alert">{simError}</p>
			{/if}
			{@render children()}
		</main>
	</div>
</div>

{#if settingsOpen}
	<AppSettings onclose={() => (settingsOpen = false)} />
{/if}

<!-- "More" sheet: admin tools + connection status, shown where there is no sidebar -->
{#if moreOpen}
	<button
		type="button"
		class="scrim z-30 cursor-default lg:hidden"
		aria-label="Close menu"
		onclick={() => (moreOpen = false)}
	></button>
	<div
		id="more-sheet"
		class="floating sheet z-40 rounded-3xl p-3.5 lg:hidden"
		style="bottom: calc(var(--tabbar-h) + 22px + env(safe-area-inset-bottom))"
		role="dialog"
		aria-label="More"
	>
		<p class="px-1 pb-2 text-[11.5px] font-medium text-[var(--muted)]">Admin tools</p>
		{#each adminLinks as link (link.href)}
			<a
				href={link.href}
				aria-current={isActive(link.href) ? 'page' : undefined}
				class="flex items-center gap-3 rounded-2xl px-3 py-2.5 transition-colors hover:bg-[var(--well)] {isActive(link.href) ? 'bg-[var(--glass-hi)]' : ''}"
			>
				<span class="well grid h-[38px] w-[38px] shrink-0 place-items-center {isActive(link.href) ? 'text-[var(--accent-text)]' : 'text-[var(--muted)]'}">
					<Icon name={link.icon} />
				</span>
				<span class="min-w-0">
					<span class="block text-sm font-medium">{link.label}</span>
					<span class="block truncate text-xs text-[var(--muted)]">{link.hint}</span>
				</span>
			</a>
		{/each}

		<dl class="mt-3 grid grid-cols-3 gap-2 border-t border-[var(--line)] pt-3 text-[11.5px]">
			{#each connections as c (c.label)}
				<div class="well min-w-0 px-2.5 py-2">
					<dt class="text-[var(--muted)]">{c.label}</dt>
					<dd class="mt-0.5 flex items-center gap-1.5 font-medium">
						{@render connectionDot(c.ok)}
						<span class="tabular truncate">{c.text}</span>
					</dd>
				</div>
			{/each}
		</dl>
	</div>
{/if}

<!-- Tab bar (phones and tablets): 4 primary destinations + More -->
<nav class="floating tabbar z-40 grid grid-cols-5 lg:hidden" aria-label="Mobile navigation">
	{#each tabLinks as link (link.href)}
		<a
			href={link.href}
			class={['tab', { active: !moreOpen && isActive(link.href) }]}
			aria-current={isActive(link.href) ? 'page' : undefined}
		>
			<span class="knob"><Icon name={link.icon} /></span>
			{link.label}
		</a>
	{/each}
	<button
		type="button"
		class={['tab', { active: moreActive }]}
		onclick={() => (moreOpen = !moreOpen)}
		aria-expanded={moreOpen}
		aria-controls="more-sheet"
	>
		<span class="knob"><Icon name="more" /></span>
		More
	</button>
</nav>

<style>
	.topbar {
		padding-top: calc(0.625rem + env(safe-area-inset-top));
		border-bottom: 1px solid var(--glass-border);
		background: var(--bar);
		-webkit-backdrop-filter: var(--bar-blur);
		backdrop-filter: var(--bar-blur);
	}
	.floating {
		position: fixed;
		left: 50%;
		width: min(480px, 100% - 24px);
		translate: -50%;
	}
	.tabbar {
		bottom: calc(12px + env(safe-area-inset-bottom));
		height: var(--tabbar-h);
		padding-inline: 10px;
		border: 1px solid var(--knob-edge);
		border-radius: 999px;
		background: var(--nav);
		-webkit-backdrop-filter: var(--nav-blur);
		backdrop-filter: var(--nav-blur);
		box-shadow: var(--nav-shadow);
	}
	.tab {
		display: flex;
		flex-direction: column;
		align-items: center;
		justify-content: center;
		gap: 2px;
		font-size: 11px;
		line-height: 1.2;
		font-weight: 500;
		color: var(--nav-text);
	}
	.knob {
		display: grid;
		place-items: center;
		width: 38px;
		height: 38px;
		border: 1px solid transparent;
		border-radius: 50%;
	}
	.tab.active {
		color: var(--accent-text);
	}
	.tab.active .knob {
		border-color: var(--knob-edge);
		background: var(--knob);
		box-shadow:
			0 6px 14px -6px rgba(20, 28, 40, 0.45),
			inset 0 1px 0 var(--knob-edge);
	}
	.tab:focus-visible {
		outline: none;
	}
	.tab:focus-visible .knob {
		outline: 2px solid var(--accent);
		outline-offset: 1px;
	}

	/* Solid fallback where blur is unavailable or less transparency is requested */
	@supports not ((backdrop-filter: blur(1px)) or (-webkit-backdrop-filter: blur(1px))) {
		.topbar,
		.tabbar {
			background: var(--popup);
		}
	}
	@media (prefers-reduced-transparency: reduce) {
		.topbar,
		.tabbar {
			background: var(--popup);
		}
	}
</style>
