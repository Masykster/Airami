export type Label = 'AMAN' | 'BERESIKO' | 'BAHAYA';
export type Source = 'device' | 'sim';
export type CommandName = 'MODE_AUTO' | 'MODE_MANUAL' | 'ON' | 'OFF' | 'VENT_OPEN' | 'VENT_CLOSE';

export interface Probabilities {
	AMAN: number;
	BERESIKO: number;
	BAHAYA: number;
}

export interface TelemetryRow {
	id?: number | null;
	ts: number;
	source: Source;
	temperature: number | null;
	humidity: number | null;
	light: number | null;
	mq2: number | null;
	sg: number | null;
	sd: number | null;
	st: number | null;
	sh: number | null;
	sv: number | null;
	wrs: number | null;
	device_status: string | null;
	led: string | null;
	vent: string | null;
	servo_angle: number | null;
	fan: number | null;
	mode: string | null;
	prediction: Label | null;
	confidence: number | null;
	probabilities: Probabilities | null;
	label: Label | null;
	inference: 'edge' | 'dashboard' | null;
	engine: string | null;
	device_model: string | null;
}

export interface ForecastSnapshot {
	at_ts: number;
	label: Label;
	confidence: number;
	probabilities: Probabilities;
	values: {
		temperature: number;
		sg: number;
	};
}

export interface RuntimeStatus {
	mqtt_configured: boolean;
	mqtt_connected: boolean;
	mqtt_error: string | null;
	mqtt_topic: string | null;
	ml_online: boolean;
	llm_configured: boolean;
	recording_label: Label | null;
	simulator_running: boolean;
	scenario: string;
	scenarios: string[];
	control_locked: boolean;
	ws_clients: number;
	offline_after_s: number;
}

export interface ClassifierMetrics {
	trained_at: string;
	dataset: string;
	synthetic: boolean;
	features: string[];
	labels: Label[];
	rows: number;
	rows_per_label: Record<string, number>;
	train_rows: number;
	test_rows: number;
	meets_guideline: boolean;
	cleaning: {
		rows_in: number;
		dropped_missing: number;
		dropped_unknown_label: number;
		dropped_out_of_range: number;
		dropped_duplicates: number;
		rows_out: number;
	};
	accuracy: number;
	precision_macro: number;
	recall_macro: number;
	f1_macro: number;
	cv_accuracy_mean: number;
	cv_accuracy_std: number;
	cv_folds: number;
	per_class: Record<string, { precision: number; recall: number; 'f1-score': number; support: number }>;
	confusion_matrix: number[][];
	feature_importance: Record<string, number>;
}

export interface ForecastMetrics {
	trained_at: string;
	dataset: string;
	synthetic: boolean;
	horizon_s: number;
	samples: number;
	sessions: number;
	cv_folds: number;
	labels: Label[];
	model: { accuracy: number; precision_macro: number; recall_macro: number; f1_macro: number };
	baseline: { accuracy: number; precision_macro: number; recall_macro: number; f1_macro: number };
	confusion_matrix: number[][];
	mae: Record<string, { model: number; persistence: number }>;
}

export interface ModelMetrics {
	classifier?: Partial<ClassifierMetrics> | null;
	forecast?: Partial<ForecastMetrics> | null;
}

export interface DatasetFileInfo {
	exists: boolean;
	path: string;
	name: string;
	rows: number;
	size_bytes: number;
}

export interface DatasetResponse {
	label_counts: Partial<Record<Label, number>>;
	total: number;
	min_rows: number;
	device_online: boolean;
	recording_label: Label | null;
	session: {
		rows: number;
		duration_min: number;
		counts: Partial<Record<Label, number>>;
	} | null;
	dataset_path: string;
	dataset_exists: boolean;
	rows: TelemetryRow[];
}

export interface ModelResponse {
	ml_online: boolean;
	min_rows: number;
	control_locked: boolean;
	metrics: {
		classifier: ClassifierMetrics | null;
		forecast: ForecastMetrics | null;
	} | null;
	datasets: {
		real: DatasetFileInfo;
		synthetic: DatasetFileInfo;
	} | null;
}

export interface TrainResponse {
	dataset: 'real' | 'synthetic';
	classifier: ClassifierMetrics | null;
	forecast: ForecastMetrics | null;
	classifier_error: string | null;
	forecast_error: string | null;
}

export interface ChatMessage {
	role: 'user' | 'assistant';
	content: string;
}

export interface FieldStats {
	min: number;
	mean: number;
	max: number;
}

export interface HistorySummary {
	readings: number;
	fields: Record<string, FieldStats>;
	predictions: Partial<Record<Label, number>>;
}

export interface HistoryResponse {
	range: string;
	source: string;
	summary: HistorySummary;
	rows: TelemetryRow[];
}

/** Mean values and condition of one evenly sized piece of a time window. */
export interface HistorySlot {
	ts: number;
	readings: number;
	temperature: number | null;
	humidity: number | null;
	mq2: number | null;
	sg: number | null;
	/** Without classifier flicker, consistent with the episodes */
	condition: Label | null;
}

/** A raised condition that held for at least 30 seconds. */
export interface HistoryEpisode {
	start: number;
	end: number;
	condition: Exclude<Label, 'AMAN'>;
	peak_sg: number;
	ongoing: boolean;
}

export interface HistoryOverview {
	from: number;
	to: number;
	slot_s: number;
	/** Seconds covered by classified readings */
	monitored_s: number;
	summary: HistorySummary;
	/** Only slots with readings, oldest first */
	slots: HistorySlot[];
	episodes: HistoryEpisode[];
}

export type WsMessage =
	| {
			type: 'snapshot';
			server_ts: number;
			status: RuntimeStatus;
			latest: TelemetryRow | null;
			forecast: ForecastSnapshot | null;
			recent: TelemetryRow[];
			metrics: ModelMetrics | null;
	  }
	| {
			type: 'telemetry';
			server_ts: number;
			row: TelemetryRow;
			forecast: ForecastSnapshot | null;
	  }
	| {
			type: 'status';
			server_ts: number;
			status: RuntimeStatus;
	  };

export const LABELS: Label[] = ['AMAN', 'BERESIKO', 'BAHAYA'];

export const LABEL_COLOR: Record<Label, string> = {
	AMAN: 'var(--led-aman)',
	BERESIKO: 'var(--led-beresiko)',
	BAHAYA: 'var(--led-bahaya)'
};

/** CSS classes that tint .pill and .notice (app.css) */
export const LABEL_TONE: Record<Label, string> = {
	AMAN: 'tone-aman',
	BERESIKO: 'tone-beresiko',
	BAHAYA: 'tone-bahaya'
};

export const LABEL_TEXT_COLOR: Record<Label, string> = {
	AMAN: 'var(--led-aman-text)',
	BERESIKO: 'var(--led-beresiko-text)',
	BAHAYA: 'var(--led-bahaya-text)'
};

export const COMMAND_GROUPS: Array<{ title: string; commands: Array<{ id: CommandName; label: string }> }> = [
	{
		title: 'Mode',
		commands: [
			{ id: 'MODE_AUTO', label: 'Auto' },
			{ id: 'MODE_MANUAL', label: 'Manual' }
		]
	},
	{
		title: 'LEDs',
		commands: [
			{ id: 'ON', label: 'All on' },
			{ id: 'OFF', label: 'All off' }
		]
	},
	{
		title: 'Ventilation',
		commands: [
			{ id: 'VENT_OPEN', label: 'Open vent' },
			{ id: 'VENT_CLOSE', label: 'Close vent' }
		]
	}
];
