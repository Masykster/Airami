export const DEFAULT_CLOUD_API = 'https://airami-web.fly.dev';
const SERVER_URL_KEY = 'airami-server-url';

export function isTauri(): boolean {
	return typeof window !== 'undefined' && '__TAURI_INTERNALS__' in window;
}

export function isMobileOs(): boolean {
	if (typeof navigator === 'undefined') return false;
	return /Android|iPhone|iPad|iPod/i.test(navigator.userAgent);
}

export function isDesktopTauri(): boolean {
	return isTauri() && !isMobileOs();
}

export function normalizeServerUrl(raw: string): string {
	const trimmed = raw.trim().replace(/\/+$/, '');
	if (!trimmed) return '';
	try {
		const parsed = new URL(trimmed);
		if (parsed.protocol !== 'http:' && parsed.protocol !== 'https:') return '';
		return parsed.toString().replace(/\/+$/, '');
	} catch {
		return '';
	}
}

export function getSavedServerUrl(): string {
	if (typeof window === 'undefined') return '';
	try {
		return normalizeServerUrl(localStorage.getItem(SERVER_URL_KEY) ?? '');
	} catch {
		return '';
	}
}

export function setSavedServerUrl(raw: string): string {
	const normalized = normalizeServerUrl(raw);
	if (typeof window === 'undefined') return normalized;
	try {
		if (normalized) localStorage.setItem(SERVER_URL_KEY, normalized);
		else localStorage.removeItem(SERVER_URL_KEY);
	} catch {
		// ignore storage errors
	}
	return normalized;
}

export function getApiBase(): string {
	const envBase = normalizeServerUrl((import.meta.env.PUBLIC_API_BASE as string | undefined) ?? '');
	if (envBase) return envBase;
	if (isTauri()) {
		return getSavedServerUrl() || DEFAULT_CLOUD_API;
	}
	return '';
}

export function getWsUrl(): string {
	const envWs = (import.meta.env.PUBLIC_WS_URL as string | undefined)?.trim();
	if (envWs) return envWs;

	const apiBase = getApiBase();
	if (apiBase) {
		const parsed = new URL(apiBase);
		const proto = parsed.protocol === 'https:' ? 'wss:' : 'ws:';
		return `${proto}//${parsed.host}${parsed.pathname.replace(/\/+$/, '')}/ws`;
	}

	if (typeof window === 'undefined') return 'ws://127.0.0.1:8080/ws';
	const proto = window.location.protocol === 'https:' ? 'wss:' : 'ws:';
	return `${proto}//${window.location.host}/ws`;
}

export async function openExternal(url: string): Promise<void> {
	if (isTauri()) {
		try {
			const { openUrl } = await import('@tauri-apps/plugin-opener');
			await openUrl(url);
			return;
		} catch {
			// Fall back to browser open below if plugin call fails.
		}
	}
	if (typeof window !== 'undefined') {
		window.open(url, '_blank', 'noopener,noreferrer');
	}
}

/** App webviews cannot save files themselves, so the Tauri app hands downloads to the system browser. */
export function startDownload(url: string): void {
	if (isTauri()) {
		void openExternal(url);
		return;
	}
	const link = document.createElement('a');
	link.href = url;
	link.download = '';
	link.click();
}
