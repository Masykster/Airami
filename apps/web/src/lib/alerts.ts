import { i18n } from './i18n/i18n.svelte';
import { readingCondition } from './insights';
import { isDesktopTauri, isMobileOs, isTauri } from './platform';
import { LABELS, type Label, type TelemetryRow } from './types';

const ALERTS_ENABLED_KEY = 'airami-alerts-enabled';
const CHANNEL_ID = 'airami-alerts';
const COOLDOWN_MS = 60_000;

export type AlertPermission = 'granted' | 'denied' | 'default' | 'unsupported';

const lastSentAt: Partial<Record<Label, number>> = {};
let channelReady = false;

/** On in the installed app, where alerts are the point; on the web only after the visitor turns them on. */
export function getAlertsEnabled(): boolean {
	if (typeof window === 'undefined') return false;
	try {
		const raw = localStorage.getItem(ALERTS_ENABLED_KEY);
		return raw === null ? isTauri() : raw === '1';
	} catch {
		return isTauri();
	}
}

export function setAlertsEnabled(enabled: boolean): void {
	if (typeof window === 'undefined') return;
	try {
		localStorage.setItem(ALERTS_ENABLED_KEY, enabled ? '1' : '0');
	} catch {
		// ignore storage errors
	}
}

function webNotifications(): boolean {
	return typeof window !== 'undefined' && 'Notification' in window && 'serviceWorker' in navigator;
}

async function ensureAndroidChannel(): Promise<void> {
	if (channelReady || !isTauri() || !isMobileOs()) return;
	if (!/Android/i.test(navigator.userAgent)) {
		channelReady = true;
		return;
	}
	try {
		const { createChannel, Importance, Visibility } = await import('@tauri-apps/plugin-notification');
		await createChannel({
			id: CHANNEL_ID,
			name: 'Airami Air-Quality Alerts',
			description: 'Alerts when air quality enters BERESIKO or BAHAYA.',
			importance: Importance.High,
			visibility: Visibility.Public,
			vibration: true,
			lights: true,
			lightColor: '#dc3c3d'
		});
		channelReady = true;
	} catch {
		// Non-Android or channel already exists; ignore safely.
	}
}

export async function checkAlertPermission(): Promise<AlertPermission> {
	if (!isTauri()) return webNotifications() ? Notification.permission : 'unsupported';
	try {
		const { isPermissionGranted } = await import('@tauri-apps/plugin-notification');
		return (await isPermissionGranted()) ? 'granted' : 'default';
	} catch {
		return 'unsupported';
	}
}

export async function requestAlertPermission(): Promise<AlertPermission> {
	if (!isTauri()) return webNotifications() ? Notification.requestPermission() : 'unsupported';
	try {
		await ensureAndroidChannel();
		const { isPermissionGranted, requestPermission } = await import('@tauri-apps/plugin-notification');
		if (await isPermissionGranted()) return 'granted';
		const status = await requestPermission();
		if (status === 'granted') return 'granted';
		if (status === 'denied') return 'denied';
		return 'default';
	} catch {
		return 'unsupported';
	}
}

async function sendLocalAlert(title: string, body: string): Promise<boolean> {
	return isTauri() ? sendAppAlert(title, body) : sendWebAlert(title, body);
}

async function sendAppAlert(title: string, body: string): Promise<boolean> {
	try {
		await ensureAndroidChannel();
		const { isPermissionGranted, sendNotification } = await import('@tauri-apps/plugin-notification');
		if (!(await isPermissionGranted())) return false;
		const isAndroid = /Android/i.test(navigator.userAgent);
		sendNotification({
			title,
			body,
			...(isAndroid ? { channelId: CHANNEL_ID } : {})
		});
		return true;
	} catch {
		return false;
	}
}

async function sendWebAlert(title: string, body: string): Promise<boolean> {
	if (!webNotifications() || Notification.permission !== 'granted') return false;
	// One tag, so a newer status replaces the older notification instead of piling up
	const options = { body, tag: 'airami-status', icon: '/icons/icon-192.png', lang: i18n.locale };
	try {
		// Android only shows notifications that come from the service worker
		const worker = await navigator.serviceWorker.getRegistration();
		if (worker) await worker.showNotification(title, options);
		else new Notification(title, options);
		return true;
	} catch {
		return false;
	}
}

/** Alerts when the settled condition gets worse. Simulated and example data never alert anyone. */
export async function notifyIfWorse(before: Label | null, now: Label | null, row: TelemetryRow): Promise<void> {
	if (row.source !== 'device' || !now || now === 'AMAN') return;
	if (before && LABELS.indexOf(now) <= LABELS.indexOf(before)) return;
	if (!getAlertsEnabled() || Date.now() - (lastSentAt[now] ?? 0) < COOLDOWN_MS) return;

	const { title, body } = i18n.t.alerts[now];
	if (await sendLocalAlert(title, body)) lastSentAt[now] = Date.now();
}

export async function sendTestAlert(): Promise<boolean> {
	if ((await requestAlertPermission()) !== 'granted') return false;
	const { title, body } = i18n.t.alerts.test;
	return sendLocalAlert(title, body);
}

export async function syncTrayStatus(row: TelemetryRow | null): Promise<void> {
	if (!isDesktopTauri()) return;
	try {
		const { invoke } = await import('@tauri-apps/api/core');
		await invoke('update_tray_status', {
			label: row && readingCondition(row),
			temp: row?.temperature ?? null,
			sg: row?.sg ?? null
		});
	} catch {
		// Ignore when running outside desktop tray context.
	}
}
