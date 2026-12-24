<script lang="ts">
	import { onMount } from 'svelte';
	import { page } from '$app/state';
	import { admin } from '$lib/admin.svelte';
	import { updateSimulator } from '$lib/api';
	import AppSettings from '$lib/components/AppSettings.svelte';
	import Brand from '$lib/components/Brand.svelte';
	import Icon, { type IconName } from '$lib/components/Icon.svelte';
	import TabBar from '$lib/components/TabBar.svelte';
	import { isTauri } from '$lib/platform';
	import { realtime } from '$lib/realtime.svelte';
	import { theme } from '$lib/theme.svelte';

	let { children } = $props();
	let mounted = $state(false);
	let simBusy = $state(false);
	let simError = $state<string | null>(null);
	let tauriApp = $state(false);
	let settingsOpen = $state(false);
	let moreOpen = $state(false);

	type NavLink = { href: string; label: string; hint?: string; icon: IconName };

	const overview: NavLink = { href: '/dev', label: 'Overview', icon: 'home' };
	const live: NavLink = { href: '/dev/live', label: 'Live', icon: 'live' };
	const history: NavLink = { href: '/dev/history', label: 'History', icon: 'history' };
	const dataset: NavLink = {
		href: '/dev/dataset',
		label: 'Dataset',
		hint: 'Label & record device readings',
		icon: 'dataset'
	};
	const model: NavLink = {
		href: '/dev/model',
		label: 'Model',
		hint: 'Train, evaluate & export edge model',
		icon: 'model'
	};
	const assistant: NavLink = { href: '/dev/assistant', label: 'Assistant', icon: 'chat' };
	const system: NavLink = {
		href: '/dev/system',
		label: 'System',
		hint: 'Connections & simulator',
		icon: 'settings'
	};

	const sidebarGroups: Array<{ title?: string; links: NavLink[] }> = [
		{ links: [overview] },
		{ title: 'Monitor', links: [live, history] },
		{ title: 'Machine learning', links: [dataset, model] },
		{ title: 'Tools', links: [assistant, system] }
	];
	// Four destinations get a slot in the mobile tab bar; the rest live under "More".
	const tabLinks = [overview, live, history, assistant];
	const moreLinks = [dataset, model, system];

	const moreActive = $derived(moreOpen || moreLinks.some((l) => isActive(l.href)));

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
		return href === '/dev' ? pathname === '/dev' : pathname.startsWith(href);
	}

	const simulator = $derived.by(() => {
		if (!realtime.status?.simulator_running) return 'Off';
		return realtime.latest?.source === 'device' && !realtime.isOffline ? 'Paused' : 'On';
	});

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
		tauriApp = isTauri();
	});

	// Close the sheet whenever the route changes.
	$effect(() => {
		page.url.pathname;
		moreOpen = false;
	});
</script>

<svelte:window onkeydown={(e) => e.key === 'Escape' && (moreOpen = false)} />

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
			<Brand href="/dev" />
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
						{#if link === model && realtime.modelSync === 'outdated'}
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
		<div class="flex gap-2">
			<a href="/status" class="btn flex-1">Back to Airami</a>
			{#if realtime.status?.control_locked}
				<button type="button" onclick={() => admin.lock()} class="btn btn-icon rounded-xl" aria-label="Lock developer area" title="Lock">
					<Icon name="lock" class="h-4 w-4" />
				</button>
			{/if}
		</div>
	</aside>

	<div class="flex min-w-0 flex-col">
		<header class="topbar flex items-center gap-3 px-3 pb-2.5 sm:px-6 lg:px-8 lg:pb-3">
			<div class="lg:hidden"><Brand href="/dev" /></div>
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
						href="/dev/dataset"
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
					title={simulator === 'Paused' ? 'The simulator waits while the ESP32 is online' : undefined}
					class="btn btn-pill {realtime.status?.simulator_running ? 'btn-primary' : ''}"
				>
					Sim: {simulator}
				</button>

				<button
					type="button"
					onclick={() => theme.toggle()}
					aria-label="Switch to {theme.isDark ? 'light' : 'dark'} theme"
					class="btn btn-icon sm:w-auto sm:px-3.5"
				>
					<Icon name={theme.isDark ? 'sun' : 'moon'} class="h-3.5 w-3.5" />
					<span class="max-sm:hidden">{theme.isDark ? 'Light' : 'Dark'}</span>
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
			{#if realtime.status && !realtime.status.control_locked}
				<p class="notice tone-beresiko mb-5">
					This server has no control password, so anyone can open this area and use its controls. Set
					<code class="tabular">AIRAMI_CONTROL_PASSWORD</code> before making it public.
				</p>
			{/if}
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

<!-- "More" sheet: remaining tools + connection status, shown where there is no sidebar -->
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
		{#each moreLinks as link (link.href)}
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
		<div class="mt-3 flex gap-2">
			<a href="/status" class="btn h-10 flex-1">Back to Airami</a>
			{#if realtime.status?.control_locked}
				<button type="button" onclick={() => admin.lock()} class="btn h-10 flex-1">Lock</button>
			{/if}
		</div>
	</div>
{/if}

<TabBar
	class="lg:hidden"
	label="Mobile navigation"
	items={[
		...tabLinks.map((link) => ({ ...link, active: !moreOpen && isActive(link.href) })),
		{
			label: 'More',
			icon: 'more',
			active: moreActive,
			onclick: () => (moreOpen = !moreOpen),
			expanded: moreOpen,
			controls: 'more-sheet'
		}
	]}
/>
