<script lang="ts">
	import { onMount } from 'svelte';
	import { admin } from '$lib/admin.svelte';
	import { ApiError, openSession } from '$lib/api';
	import { formatDuration } from '$lib/format';
	import { isTauri } from '$lib/platform';
	import AppSettings from './AppSettings.svelte';
	import Icon from './Icon.svelte';

	let password = $state('');
	let checking = $state(true);
	let error = $state<string | null>(null);
	let tauriApp = $state(false);
	let settingsOpen = $state(false);

	// A stored password, or a server without one, opens the area without asking
	onMount(() => {
		tauriApp = isTauri();
		check(admin.password, true);
	});

	async function check(candidate: string, automatic = false) {
		checking = true;
		error = null;
		try {
			await openSession(candidate);
			admin.unlock(candidate);
		} catch (err) {
			const status = err instanceof ApiError ? err.status : null;
			if (status === 429) {
				error = `Too many wrong passwords. Try again in ${formatDuration((err as ApiError).retryAfterS ?? 900)}.`;
			} else if (status !== 401) {
				error = 'Cannot reach the Airami server. Check the connection and try again.';
			} else if (!automatic) {
				error = 'Wrong password.';
			}
		} finally {
			checking = false;
		}
	}
</script>

<div class="card mx-auto w-full max-w-sm p-6">
	<span class="grid h-11 w-11 place-items-center rounded-full text-white [background:var(--accent-fill)]">
		<Icon name="lock" />
	</span>
	<h1 class="page-title mt-4">Developer area</h1>
	<p class="mt-1 text-sm text-[var(--muted)]">
		Raw telemetry, datasets, models and device controls. The public pages do not need a password.
	</p>

	<form
		class="mt-5 flex flex-col gap-3"
		onsubmit={(e) => {
			e.preventDefault();
			check(password);
		}}
	>
		<label class="flex flex-col gap-1.5 text-xs font-medium">
			Control password
			<input
				type="password"
				bind:value={password}
				autocomplete="current-password"
				disabled={checking}
				class="field h-11 text-sm"
			/>
		</label>
		{#if error}
			<p class="notice tone-bahaya" role="alert">{error}</p>
		{/if}
		<button type="submit" disabled={checking || !password} class="btn btn-primary h-11 text-sm">
			{checking ? 'Checking…' : 'Open developer area'}
		</button>
	</form>
	<div class="mt-4 flex justify-between gap-3 text-xs font-medium text-[var(--accent-text)]">
		<a href="/status" class="underline underline-offset-3">Back to Airami</a>
		{#if tauriApp}
			<!-- The app may point at a server that is down, so its address stays reachable from here -->
			<button type="button" onclick={() => (settingsOpen = true)} class="underline underline-offset-3">
				App settings
			</button>
		{/if}
	</div>
</div>

{#if settingsOpen}
	<AppSettings
		onclose={() => {
			settingsOpen = false;
			check(password, true);
		}}
	/>
{/if}
