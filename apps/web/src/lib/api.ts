import { admin } from './admin.svelte';
import { getApiBase, getWsUrl, startDownload } from './platform';
import type {
	ChatMessage,
	CommandName,
	DatasetResponse,
	HistoryOverview,
	HistoryResponse,
	Label,
	ModelResponse,
	RuntimeStatus,
	TelemetryRow,
	TrainResponse
} from './types';

export class ApiError extends Error {
	constructor(
		message: string,
		readonly status: number,
		/** Seconds to wait after a 429 */
		readonly retryAfterS: number | null = null
	) {
		super(message);
	}
}

export function wsUrl(): string {
	return getWsUrl();
}

async function request(path: string, init: RequestInit = {}, password = admin.password): Promise<Response> {
	const headers = new Headers(init.headers);
	if (password) headers.set('X-Control-Password', password);
	const res = await fetch(`${getApiBase()}${path}`, { ...init, headers });
	if (res.ok) return res;
	if (res.status === 401) admin.lock();
	const data = await res.json().catch(() => ({}));
	throw new ApiError(
		data.detail ?? data.error ?? `Request failed (${res.status})`,
		res.status,
		data.retry_after_s ?? null
	);
}

async function get<T>(path: string): Promise<T> {
	return (await request(path)).json();
}

async function post<T>(path: string, body: unknown = {}): Promise<T> {
	const res = await request(path, {
		method: 'POST',
		headers: { 'Content-Type': 'application/json' },
		body: JSON.stringify(body)
	});
	return res.json();
}

// ── Public ──

export function fetchHistoryOverview(range: string, source: string): Promise<HistoryOverview> {
	return get(`/api/history/summary?${new URLSearchParams({ range, source })}`);
}

/** Newest reading from the ESP32, even when simulated rows are more recent. */
export async function fetchLatestDeviceReading(): Promise<TelemetryRow | null> {
	return (await get<{ latest: TelemetryRow | null }>('/api/live?source=device')).latest;
}

export function askAssistant(messages: ChatMessage[]): Promise<{ context: string; answer: string }> {
	return post('/api/assistant', { messages });
}

// ── Developer area: these need the control password ──

/** Resolves when the server accepts `password`, or needs none. */
export async function openSession(password: string): Promise<void> {
	await request('/api/session', {}, password);
}

/** Downloads a protected file. Links cannot carry the password, so the URL gets a one-time token. */
export async function download(path: string): Promise<void> {
	const { token } = await post<{ token: string }>('/api/download-token');
	startDownload(`${getApiBase()}${path}${path.includes('?') ? '&' : '?'}token=${token}`);
}

export function historyCsvPath(range: string, source: string): string {
	return `/api/history.csv?${new URLSearchParams({ range, source })}`;
}
export const DATASET_CSV_PATH = '/api/dataset.csv';
export const EDGE_MODEL_PATH = '/api/model/edge.py';

export function fetchRawHistory(range: string, source: string, limit: number): Promise<HistoryResponse> {
	return get(`/api/history?${new URLSearchParams({ range, source, limit: String(limit) })}`);
}

export async function updateSimulator(payload: { running?: boolean; scenario?: string }): Promise<RuntimeStatus> {
	return (await post<{ status: RuntimeStatus }>('/api/simulator', payload)).status;
}

export async function sendCommand(command: CommandName): Promise<void> {
	await post('/api/command', { command });
}

export function fetchDataset(): Promise<DatasetResponse> {
	return get('/api/dataset');
}

export async function setRecording(label: Label | null): Promise<Label | null> {
	return (await post<{ recording_label?: Label | null }>('/api/recording', { label })).recording_label ?? null;
}

export function exportDatasetCsv(): Promise<{ rows: number; path: string }> {
	return post('/api/dataset/export');
}

export async function discardDatasetLabel(label: Label): Promise<number> {
	return (await post<{ cleared?: number }>('/api/dataset/discard', { label })).cleared ?? 0;
}

export function fetchModelInfo(): Promise<ModelResponse> {
	return get('/api/model');
}

export function generateSyntheticDataset(): Promise<{
	info: { rows: number; name: string };
	sessions: number;
	counts: Record<string, number>;
}> {
	return post('/api/model/synthetic');
}

export function trainModels(dataset: 'real' | 'synthetic'): Promise<TrainResponse> {
	return post('/api/model/train', { dataset });
}

export function exportEdgeModel(): Promise<{
	path: string;
	version: string;
	synthetic: boolean;
	size_bytes: number;
}> {
	return post('/api/model/export-edge');
}

export function fetchAssistantContext(): Promise<{ context: string }> {
	return get('/api/assistant/context');
}
