import { fetchLatestDeviceReading } from './api';
import { demo } from './demo.svelte';
import { readingCondition, settledCondition } from './insights';
import { realtime } from './realtime.svelte';
import type { ForecastSnapshot, Label, TelemetryRow } from './types';

/** Where the public pages get their data. Everything except `device` must be labelled on screen. */
export type ViewSource = 'connecting' | 'device' | 'simulation' | 'demo' | 'offline';

/**
 * Decides what visitors may see. Simulated readings only count while the simulator runs, and an old
 * reading is never presented as the current status.
 */
class PublicView {
	private lastDeviceReading = $state<TelemetryRow | null>(null);

	readonly source: ViewSource = $derived.by(() => {
		if (demo.active) return 'demo';
		if (!realtime.status) return 'connecting';
		// Without a connection the silence may be on this side, not the ESP32's
		if (!realtime.latest || realtime.isOffline) return realtime.connected ? 'offline' : 'connecting';
		return realtime.latest.source === 'device' ? 'device' : 'simulation';
	});

	readonly recent: TelemetryRow[] = $derived(
		this.source === 'demo' ? demo.recent : this.source === 'offline' || this.source === 'connecting' ? [] : realtime.recent
	);

	/** Newest reading, or the last one the ESP32 sent when it is offline. */
	readonly latest: TelemetryRow | null = $derived.by(() => {
		if (this.source !== 'offline') return this.recent.at(-1) ?? null;
		return realtime.latest?.source === 'device' ? realtime.latest : this.lastDeviceReading;
	});

	readonly condition: Label | null = $derived(
		this.source === 'demo'
			? demo.condition
			: this.source === 'offline'
				? this.latest && readingCondition(this.latest)
				: settledCondition(this.recent)
	);

	readonly forecast: ForecastSnapshot | null = $derived(
		this.source === 'demo'
			? demo.forecast
			: this.source === 'device' || this.source === 'simulation'
				? realtime.forecast
				: null
	);

	/** Seconds since `latest` was measured. */
	readonly age: number | null = $derived(
		this.latest === null ? null : this.source === 'demo' ? 0 : Math.max(0, realtime.nowSec - this.latest.ts)
	);

	/** The live stream may only hold simulated rows, so ask for the ESP32's last reading. */
	async loadLastDeviceReading() {
		try {
			this.lastDeviceReading = await fetchLatestDeviceReading();
		} catch {
			// Without it the page says that the last contact is unknown
		}
	}
}

export const view = new PublicView();
