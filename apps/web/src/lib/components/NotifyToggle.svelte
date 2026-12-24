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
	import { i18n } from '$lib/i18n/i18n.svelte';
	import Icon from './Icon.svelte';

	const t = $derived(i18n.t.status.notify);

	let permission = $state<AlertPermission>('unsupported');
	let enabled = $state(false);
	let busy = $state(false);

	const on = $derived(enabled && permission === 'granted');

	onMount(async () => {
		enabled = getAlertsEnabled();
		permission = await checkAlertPermission();
	});

	async function toggle() {
		busy = true;
		if (on) {
			setAlertsEnabled((enabled = false));
		} else {
			permission = await requestAlertPermission();
			if (permission === 'granted') {
				setAlertsEnabled((enabled = true));
				await sendTestAlert(); // shows what an alert looks like
			}
		}
		busy = false;
	}
</script>

{#if permission !== 'unsupported'}
	<section class="card flex flex-col items-start gap-4 p-5">
		<div class="flex gap-3">
			<Icon name="bell" class="mt-0.5 h-5 w-5 text-[var(--accent-text)]" />
			<div>
				<h2 class="text-lg leading-snug font-semibold">{t.title}</h2>
				<p class="mt-1 text-sm text-[var(--muted)]" role="status">{permission === 'denied' ? t.blocked : t.text}</p>
			</div>
		</div>
		{#if permission !== 'denied'}
			<button
				type="button"
				onclick={toggle}
				disabled={busy}
				aria-pressed={on}
				class="btn btn-pill h-11 px-6 text-base {on ? '' : 'btn-primary'}"
			>
				{on ? t.turnOff : t.turnOn}
			</button>
		{/if}
	</section>
{/if}
