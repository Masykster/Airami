import { browser } from '$app/environment';
import { wsUrl } from './api';
import { notifyIfWorse, syncTrayStatus } from './alerts';
import { settledCondition } from './insights';
import type { ForecastSnapshot, ModelMetrics, RuntimeStatus, TelemetryRow, WsMessage } from './types';

const MAX_RECENT = 360;
const WINDOW_S = 600;
/** After this long in the background the connection may be dead without the browser saying so. */
const SUSPENDED_MS = 30_000;

class AiramiRealtimeStore {
	connected = $state(false);
	reconnecting = $state(false);
	latencyMs = $state<number | null>(null);
	lastError = $state<string | null>(null);

	status = $state<RuntimeStatus | null>(null);
	latest = $state<TelemetryRow | null>(null);
	forecast = $state<ForecastSnapshot | null>(null);
	metrics = $state<ModelMetrics | null>(null);
	recent = $state<TelemetryRow[]>([]);
	nowSec = $state(Date.now() / 1000);

	private socket: WebSocket | null = null;
	private retryTimer: ReturnType<typeof setTimeout> | null = null;
	private clockTimer: ReturnType<typeof setInterval> | null = null;
	/** Server clock minus this device's clock. Phones and PCs can be minutes off, which would look like an outage. */
	private clockOffsetS = 0;
	private backoffMs = 500;
	private started = false;
	private hiddenAt = 0;

	start() {
		if (!browser || this.started) return;
		this.started = true;
		this.connect();
		this.clockTimer = setInterval(() => {
			this.nowSec = Date.now() / 1000 + this.clockOffsetS;
		}, 1000);
		document.addEventListener('visibilitychange', this.onVisibilityChange);
		window.addEventListener('online', this.onOnline);
	}

	/** Phones suspend open pages. Coming back gets a fresh snapshot instead of an old status. */
	private onVisibilityChange = () => {
		if (document.hidden) this.hiddenAt = Date.now();
		else if (Date.now() - this.hiddenAt > SUSPENDED_MS) this.reconnect();
	};

	private onOnline = () => this.reconnect();

	stop() {
		if (!this.started) return;
		this.started = false;
		document.removeEventListener('visibilitychange', this.onVisibilityChange);
		window.removeEventListener('online', this.onOnline);
		if (this.retryTimer) {
			clearTimeout(this.retryTimer);
			this.retryTimer = null;
		}
		if (this.clockTimer) {
			clearInterval(this.clockTimer);
			this.clockTimer = null;
		}
		if (this.socket) {
			this.socket.close();
			this.socket = null;
		}
		this.connected = false;
	}

	reconnect(resetData = false) {
		if (!browser) return;
		if (this.retryTimer) {
			clearTimeout(this.retryTimer);
			this.retryTimer = null;
		}
		if (this.socket) {
			const old = this.socket;
			this.socket = null;
			old.onclose = null;
			old.close();
		}
		this.connected = false;
		this.reconnecting = true;
		this.backoffMs = 500;
		this.lastError = null;
		if (resetData) {
			this.status = null;
			this.latest = null;
			this.forecast = null;
			this.metrics = null;
			this.recent = [];
			this.latencyMs = null;
		}
		this.started = true;
		this.connect();
	}

	private connect() {
		if (!browser || !this.started) return;
		try {
			const ws = new WebSocket(wsUrl());
			this.socket = ws;

			ws.onopen = () => {
				this.connected = true;
				this.reconnecting = false;
				this.lastError = null;
				this.backoffMs = 500;
			};

			ws.onmessage = (event) => {
				const receivedMs = Date.now();
				try {
					const msg = JSON.parse(event.data) as WsMessage;
					if (typeof msg.server_ts === 'number') {
						this.clockOffsetS = msg.server_ts - receivedMs / 1000;
						this.nowSec = msg.server_ts;
						const delta = receivedMs - msg.server_ts * 1000;
						if (delta >= 0 && delta < 10000) {
							this.latencyMs = Math.round(delta);
						}
					}
					this.handleMessage(msg);
				} catch {
					// Ignore malformed frame
				}
			};

			ws.onerror = () => {
				this.lastError = 'WebSocket connection issue';
			};

			ws.onclose = () => {
				this.connected = false;
				this.socket = null;
				if (!this.started) return;
				this.reconnecting = true;
				const delay = this.backoffMs;
				this.backoffMs = Math.min(this.backoffMs * 2, 10000);
				this.retryTimer = setTimeout(() => this.connect(), delay);
			};
		} catch (err) {
			this.lastError = err instanceof Error ? err.message : 'Unable to open WebSocket';
			this.reconnecting = true;
			this.retryTimer = setTimeout(() => this.connect(), this.backoffMs);
		}
	}

	private handleMessage(msg: WsMessage) {
		if (msg.type === 'snapshot') {
			this.status = msg.status;
			this.latest = msg.latest;
			this.forecast = msg.forecast;
			this.metrics = msg.metrics;
			this.recent = msg.recent.slice(-MAX_RECENT);
			void syncTrayStatus(msg.latest);
			return;
		}
		if (msg.type === 'status') {
			this.status = msg.status;
			return;
		}
		if (msg.type === 'telemetry') {
			const before = settledCondition(this.recent);
			const row = msg.row;
			const sourceChanged = this.latest !== null && this.latest.source !== row.source;
			this.latest = row;
			this.forecast = msg.forecast ?? null;
			const cutoff = row.ts - WINDOW_S;
			const base = sourceChanged ? [] : this.recent.filter((r) => r.ts >= cutoff);
			base.push(row);
			this.recent = base.slice(-MAX_RECENT);
			void syncTrayStatus(row);
			void notifyIfWorse(before, settledCondition(this.recent), row);
		}
	}

	get ageSec(): number | null {
		if (!this.latest) return null;
		return Math.max(0, this.nowSec - this.latest.ts);
	}

	get isOffline(): boolean {
		const threshold = this.status?.offline_after_s ?? 15;
		const age = this.ageSec;
		return age === null || age > threshold;
	}

	/** Whether the ESP32 runs the same model as the dashboard; `null` when either version is unknown. */
	get modelSync(): 'synced' | 'outdated' | null {
		const onDevice = this.latest?.device_model;
		const trained = this.metrics?.classifier?.trained_at;
		if (!onDevice || !trained) return null;
		return onDevice === trained ? 'synced' : 'outdated';
	}
}

export const realtime = new AiramiRealtimeStore();
