import { isDesktopTauri, isMobileOs, isTauri } from './platform';
import type { Label, TelemetryRow } from './types';

const ALERTS_ENABLED_KEY = 'airami-alerts-enabled';
const CHANNEL_ID = 'airami-alerts';
const COOLDOWN_MS = 60_000;

export type AlertPermission = 'granted' | 'denied' | 'default' | 'unsupported';

const lastSentAt: Record<string, number> = {};
let channelReady = false;

export function getAlertsEnabled(): boolean {
	if (typeof window === 'undefined') return true;
	try {
		const raw = localStorage.getItem(ALERTS_ENABLED_KEY);
		return raw === null ? true : raw === '1';
	} catch {
		return true;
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
	if (!isTauri()) return 'unsupported';
	try {
		const { isPermissionGranted } = await import('@tauri-apps/plugin-notification');
		return (await isPermissionGranted()) ? 'granted' : 'default';
	} catch {
		return 'unsupported';
	}
}

export async function requestAlertPermission(): Promise<AlertPermission> {
	if (!isTauri()) return 'unsupported';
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
	if (!isTauri()) return false;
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

function formatSummary(row: TelemetryRow): string {
	const parts: string[] = [];
	if (row.sg != null) parts.push(`SG ${row.sg.toFixed(0)}`);
	if (row.temperature != null) parts.push(`${row.temperature.toFixed(1)} °C`);
	if (row.humidity != null) parts.push(`RH ${Math.round(row.humidity)}%`);
	if (row.source === 'sim') parts.push('simulation');
	return parts.length > 0 ? parts.join(' · ') : 'New sensor reading received.';
}

export async function maybeNotifyTransition(
	prevLabel: Label | null | undefined,
	nextLabel: Label | null | undefined,
	row: TelemetryRow
): Promise<void> {
	if (!isTauri() || !getAlertsEnabled()) return;
	if (nextLabel !== 'BERESIKO' && nextLabel !== 'BAHAYA') return;
	if (prevLabel === nextLabel) return;

	const now = Date.now();
	if (now - (lastSentAt[nextLabel] ?? 0) < COOLDOWN_MS) return;

	const title = nextLabel === 'BAHAYA' ? 'Airami — BAHAYA' : 'Airami — BERESIKO';
	const body =
		nextLabel === 'BAHAYA'
			? `Dangerous smoke/gas level. ${formatSummary(row)}`
			: `Elevated air-quality risk. ${formatSummary(row)}`;

	const ok = await sendLocalAlert(title, body);
	if (ok) lastSentAt[nextLabel] = now;
}

export async function sendTestAlert(): Promise<boolean> {
	if (!isTauri()) return false;
	const perm = await requestAlertPermission();
	if (perm !== 'granted') return false;
	return sendLocalAlert('Airami — Test Alert', 'Notifications are working on this device.');
}

export async function syncTrayStatus(row: TelemetryRow | null): Promise<void> {
	if (!isDesktopTauri()) return;
	try {
		const { invoke } = await import('@tauri-apps/api/core');
		await invoke('update_tray_status', {
			label: row?.prediction ?? null,
			temp: row?.temperature ?? null,
			sg: row?.sg ?? null
		});
	} catch {
		// Ignore when running outside desktop tray context.
	}
}
