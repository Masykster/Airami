import type {
	ChatMessage,
	CommandName,
	DatasetResponse,
	HistoryResponse,
	Label,
	ModelResponse,
	RuntimeStatus,
	TrainResponse
} from './types';

const API_BASE = (import.meta.env.PUBLIC_API_BASE as string | undefined)?.replace(/\/$/, '') ?? '';

export function apiUrl(path: string): string {
	return `${API_BASE}${path}`;
}

export function wsUrl(): string {
	if (import.meta.env.PUBLIC_WS_URL) {
		return import.meta.env.PUBLIC_WS_URL as string;
	}
	if (typeof window === 'undefined') return 'ws://127.0.0.1:8080/ws';
	const proto = window.location.protocol === 'https:' ? 'wss:' : 'ws:';
	return `${proto}//${window.location.host}/ws`;
}

function jsonHeaders(password?: string): Record<string, string> {
	const headers: Record<string, string> = { 'Content-Type': 'application/json' };
	if (password) headers['X-Control-Password'] = password;
	return headers;
}

async function parseError(res: Response, fallback: string): Promise<string> {
	const data = await res.json().catch(() => ({}));
	return data.detail ?? data.error ?? `${fallback} (${res.status})`;
}

export async function fetchHistory(range: string, source: string): Promise<HistoryResponse> {
	const params = new URLSearchParams({ range, source });
	const res = await fetch(apiUrl(`/api/history?${params.toString()}`));
	if (!res.ok) throw new Error(await parseError(res, 'History request failed'));
	return res.json();
}

export function historyCsvUrl(range: string, source: string): string {
	const params = new URLSearchParams({ range, source });
	return apiUrl(`/api/history.csv?${params.toString()}`);
}

export async function updateSimulator(payload: {
	running?: boolean;
	scenario?: string;
}): Promise<RuntimeStatus> {
	const res = await fetch(apiUrl('/api/simulator'), {
		method: 'POST',
		headers: jsonHeaders(),
		body: JSON.stringify(payload)
	});
	if (!res.ok) throw new Error(await parseError(res, 'Simulator update failed'));
	const data = await res.json();
	return data.status;
}

export async function sendCommand(command: CommandName, password?: string): Promise<void> {
	const res = await fetch(apiUrl('/api/command'), {
		method: 'POST',
		headers: jsonHeaders(password),
		body: JSON.stringify({ command })
	});
	if (!res.ok) throw new Error(await parseError(res, 'Command failed'));
}

export async function fetchDataset(): Promise<DatasetResponse> {
	const res = await fetch(apiUrl('/api/dataset'));
	if (!res.ok) throw new Error(await parseError(res, 'Dataset request failed'));
	return res.json();
}

export function datasetCsvUrl(): string {
	return apiUrl('/api/dataset.csv');
}

export async function setRecording(label: Label | null, password?: string): Promise<Label | null> {
	const res = await fetch(apiUrl('/api/recording'), {
		method: 'POST',
		headers: jsonHeaders(password),
		body: JSON.stringify({ label })
	});
	if (!res.ok) throw new Error(await parseError(res, 'Recording update failed'));
	const data = await res.json();
	return data.recording_label ?? null;
}

export async function exportDatasetCsv(password?: string): Promise<{ rows: number; path: string }> {
	const res = await fetch(apiUrl('/api/dataset/export'), {
		method: 'POST',
		headers: jsonHeaders(password)
	});
	if (!res.ok) throw new Error(await parseError(res, 'Dataset export failed'));
	return res.json();
}

export async function discardDatasetLabel(label: Label, password?: string): Promise<number> {
	const res = await fetch(apiUrl('/api/dataset/discard'), {
		method: 'POST',
		headers: jsonHeaders(password),
		body: JSON.stringify({ label })
	});
	if (!res.ok) throw new Error(await parseError(res, 'Discard failed'));
	const data = await res.json();
	return data.cleared ?? 0;
}

export async function fetchModelInfo(): Promise<ModelResponse> {
	const res = await fetch(apiUrl('/api/model'));
	if (!res.ok) throw new Error(await parseError(res, 'Model request failed'));
	return res.json();
}

export async function generateSyntheticDataset(password?: string): Promise<{
	info: { rows: number; name: string };
	sessions: number;
	counts: Record<string, number>;
}> {
	const res = await fetch(apiUrl('/api/model/synthetic'), {
		method: 'POST',
		headers: jsonHeaders(password)
	});
	if (!res.ok) throw new Error(await parseError(res, 'Synthetic generation failed'));
	return res.json();
}

export async function trainModels(dataset: 'real' | 'synthetic', password?: string): Promise<TrainResponse> {
	const res = await fetch(apiUrl('/api/model/train'), {
		method: 'POST',
		headers: jsonHeaders(password),
		body: JSON.stringify({ dataset })
	});
	if (!res.ok) throw new Error(await parseError(res, 'Training failed'));
	return res.json();
}

export async function exportEdgeModel(password?: string): Promise<{
	path: string;
	version: string;
	synthetic: boolean;
	size_bytes: number;
}> {
	const res = await fetch(apiUrl('/api/model/export-edge'), {
		method: 'POST',
		headers: jsonHeaders(password)
	});
	if (!res.ok) throw new Error(await parseError(res, 'Edge export failed'));
	return res.json();
}

export function edgeModelDownloadUrl(): string {
	return apiUrl('/api/model/edge.py');
}

export async function fetchAssistantContext(): Promise<{ context: string }> {
	const res = await fetch(apiUrl('/api/assistant/context'));
	if (!res.ok) throw new Error(await parseError(res, 'Context unavailable'));
	return res.json();
}

export async function askAssistant(
	messages: ChatMessage[],
	password?: string
): Promise<{ context: string; answer: string }> {
	const res = await fetch(apiUrl('/api/assistant'), {
		method: 'POST',
		headers: jsonHeaders(password),
		body: JSON.stringify({ messages })
	});
	if (!res.ok) throw new Error(await parseError(res, 'Assistant unavailable'));
	return res.json();
}
