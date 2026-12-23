<script lang="ts">
	import { onMount } from 'svelte';
	import {
		checkAlertPermission,
		getAlertsEnabled,
		requestAlertPermission,
		sendTestAlert,
		setAlertsEnabled,
		type AlertPermission
	} from '$lib/alerts';
	import { DEFAULT_CLOUD_API, getApiBase, normalizeServerUrl, setSavedServerUrl } from '$lib/platform';
	import { realtime } from '$lib/realtime.svelte';

	/** Backend URL and local notifications for the Tauri app. Mount it to open it. */
	let { onclose }: { onclose: () => void } = $props();

	let dialog: HTMLDialogElement;
	let serverInput = $state(getApiBase() || DEFAULT_CLOUD_API);
	let serverError = $state<string | null>(null);
	let alertsEnabled = $state(getAlertsEnabled());
	let alertPermission = $state<AlertPermission | null>(null);
	let alertNotice = $state<string | null>(null);

	onMount(async () => {
		dialog.showModal();
		alertPermission = await checkAlertPermission();
	});

	function applyServer(raw: string) {
		const normalized = normalizeServerUrl(raw);
		if (!normalized) {
			serverError = 'Enter a valid http:// or https:// server URL.';
			return;
		}
		setSavedServerUrl(normalized);
		dialog.close();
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
</script>

<dialog
	bind:this={dialog}
	{onclose}
	aria-labelledby="settings-title"
	class="sheet m-auto w-[calc(100%-2rem)] max-w-md rounded-3xl p-5 text-[var(--fg)] backdrop:bg-[rgba(15,20,30,0.45)]"
>
	<h2 id="settings-title" class="text-base font-semibold">Airami App Settings</h2>
	<p class="mt-1 text-xs text-[var(--muted)]">Configure backend URL and local notifications on this device.</p>

	<section class="mt-4 border-b border-[var(--line)] pb-4">
		<h3 class="text-xs font-medium">Notifications (BERESIKO / BAHAYA)</h3>
		<p class="mt-0.5 text-[11.5px] text-[var(--muted)]">
			Permission: <span class="tabular text-[var(--fg)]">{alertPermission ?? 'checking…'}</span> · Local alerts fire while the app is running (60s cooldown per level).
		</p>
		<div class="mt-3 flex flex-wrap items-center gap-3">
			<label class="flex cursor-pointer items-center gap-2 text-xs">
				<input
					type="checkbox"
					checked={alertsEnabled}
					onchange={(e) => toggleAlerts(e.currentTarget.checked)}
					class="accent-[var(--accent)]"
				/>
				<span>Enable alerts</span>
			</label>
			{#if alertPermission && alertPermission !== 'granted'}
				<button type="button" onclick={handleRequestPerm} class="btn">Allow</button>
			{/if}
			<button type="button" onclick={handleTestAlert} class="btn">Test alert</button>
		</div>
		{#if alertNotice}
			<p class="mt-2 text-[11.5px] text-[var(--accent-text)]" role="status">{alertNotice}</p>
		{/if}
	</section>

	<section class="mt-4">
		<h3 class="text-xs font-medium">Backend Server</h3>
		<div class="mt-2 flex flex-wrap gap-2">
			<button type="button" onclick={() => applyServer(DEFAULT_CLOUD_API)} class="btn">Cloud (Fly.io)</button>
			<button type="button" onclick={() => applyServer('http://127.0.0.1:8080')} class="btn">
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
				aria-label="Backend server URL"
				placeholder="https://airami-web.fly.dev"
				class="field tabular w-full"
			/>
			{#if serverError}
				<p class="text-xs text-[var(--led-bahaya-text)]" role="alert">{serverError}</p>
			{/if}
			<div class="flex justify-end gap-2">
				<button type="button" onclick={() => dialog.close()} class="btn">Close</button>
				<button type="submit" class="btn btn-primary">Connect</button>
			</div>
		</form>
	</section>
</dialog>
