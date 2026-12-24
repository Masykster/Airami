<script lang="ts">
	import { page } from '$app/state';
	import Brand from '$lib/components/Brand.svelte';
	import Icon, { type IconName } from '$lib/components/Icon.svelte';
	import TabBar from '$lib/components/TabBar.svelte';
	import { i18n, type Locale } from '$lib/i18n/i18n.svelte';
	import { DEFAULT_CLOUD_API } from '$lib/platform';
	import { theme } from '$lib/theme.svelte';

	let { children } = $props();

	const t = $derived(i18n.t);
	const links: Array<{ href: string; label: string; icon: IconName; active: boolean }> = $derived([
		link('/status', t.nav.status, 'home'),
		link('/history', t.nav.history, 'history'),
		link('/assistant', t.nav.assistant, 'chat'),
		link('/guide', t.nav.guide, 'guide')
	]);
	// The landing page introduces Airami; its buttons lead on, so it has no tab bar to choose from
	const landing = $derived(page.url.pathname === '/');

	const LOCALES: Array<{ key: Locale; name: string }> = [
		{ key: 'id', name: 'Bahasa Indonesia' },
		{ key: 'en', name: 'English' }
	];

	function link(href: string, label: string, icon: IconName) {
		return { href, label, icon, active: page.url.pathname.startsWith(href) };
	}
</script>

<svelte:head>
	<meta name="description" content={t.meta.description} />
	<link rel="canonical" href="{DEFAULT_CLOUD_API}{page.url.pathname}" />
	<!-- Preview when someone shares a link -->
	<meta property="og:type" content="website" />
	<meta property="og:site_name" content="Airami" />
	<meta property="og:title" content={t.landing.title} />
	<meta property="og:description" content={t.meta.description} />
	<meta property="og:url" content="{DEFAULT_CLOUD_API}{page.url.pathname}" />
	<meta property="og:image" content="{DEFAULT_CLOUD_API}/og.jpg" />
	<meta property="og:image:width" content="1200" />
	<meta property="og:image:height" content="630" />
	<meta name="twitter:card" content="summary_large_image" />
</svelte:head>

<a
	href="#content"
	class="btn btn-primary fixed top-3 left-3 z-50 h-11 -translate-y-20 text-sm focus:translate-y-0"
>
	{t.nav.skip}
</a>

<div
	class="flex min-h-dvh flex-col text-base {landing
		? 'pb-[env(safe-area-inset-bottom)]'
		: 'pb-[calc(var(--tabbar-h)+28px+env(safe-area-inset-bottom))] md:pb-0'}"
>
	<header class="topbar">
		<div class="mx-auto flex w-full max-w-5xl items-center gap-3 px-4 pb-2.5 sm:px-6">
			<Brand href="/" label={t.nav.home} />

			<nav class="ml-6 hidden gap-1 md:flex" aria-label={t.nav.main}>
				{#each links as item (item.href)}
					<a
						href={item.href}
						aria-current={item.active ? 'page' : undefined}
						class="rounded-full px-4 py-2 text-[15px] font-medium transition-colors {item.active
							? 'bg-[var(--glass-hi)] text-[var(--fg)] shadow-sm'
							: 'text-[var(--muted)] hover:bg-[var(--well)] hover:text-[var(--fg)]'}"
					>
						{item.label}
					</a>
				{/each}
			</nav>

			<div class="ml-auto flex items-center gap-2">
				<div class="well flex rounded-full p-[3px]" role="group" aria-label={t.nav.language}>
					{#each LOCALES as option (option.key)}
						<button
							type="button"
							lang={option.key}
							aria-label={option.name}
							aria-pressed={i18n.locale === option.key}
							onclick={() => i18n.set(option.key)}
							class="h-[34px] min-w-10 rounded-full px-2.5 text-sm font-medium uppercase transition-colors {i18n.locale === option.key
								? 'bg-[var(--glass-hi)] text-[var(--fg)] shadow-sm'
								: 'text-[var(--muted)] hover:text-[var(--fg)]'}"
						>
							{option.key}
						</button>
					{/each}
				</div>
				<button
					type="button"
					onclick={() => theme.toggle()}
					aria-label={theme.isDark ? t.nav.lightTheme : t.nav.darkTheme}
					title={theme.isDark ? t.nav.lightTheme : t.nav.darkTheme}
					class="btn btn-icon h-10 w-10"
				>
					<Icon name={theme.isDark ? 'sun' : 'moon'} class="h-[18px] w-[18px]" />
				</button>
			</div>
		</div>
	</header>

	<main id="content" tabindex="-1" class="mx-auto w-full max-w-5xl flex-1 px-4 pt-6 pb-10 outline-none sm:px-6 sm:pt-8">
		{@render children()}
	</main>

	<footer class="border-t border-[var(--glass-border)]">
		<div class="mx-auto flex w-full max-w-5xl flex-wrap items-center justify-between gap-x-6 gap-y-2 px-4 py-5 text-sm text-[var(--muted)] sm:px-6">
			<p>{t.footer.about}</p>
			<div class="flex gap-5">
				<a href="https://github.com/Masykster/Airami" class="py-1 underline underline-offset-3 hover:text-[var(--fg)]">
					{t.footer.source}
				</a>
				<a href="/dev" class="py-1 underline underline-offset-3 hover:text-[var(--fg)]">{t.footer.developer}</a>
			</div>
		</div>
	</footer>
</div>

{#if !landing}
	<TabBar class="md:hidden" label={t.nav.main} items={links} />
{/if}
