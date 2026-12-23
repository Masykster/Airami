import { LABELS, LABEL_TONE, type Label, type TelemetryRow } from './types';

/** Pure derivations over the realtime window (rows sorted by time, oldest first). */

type NumericField = 'temperature' | 'humidity' | 'mq2' | 'sg';

export interface Point {
	ts: number;
	value: number;
}

export interface DeviceEvent {
	ts: number;
	text: string;
	tone: string;
}

/** Change since the start of the window, e.g. "+0.4 °C in 10 min". */
export function trendText(rows: TelemetryRow[], field: NumericField, unit = '', digits = 0): string {
	const last = rows.at(-1);
	const current = last?.[field];
	if (!last || current == null) return 'No reading';
	const first = rows.find((r) => r[field] != null)!;
	if (first === last) return 'First reading';
	const span = formatWindow(last.ts - first.ts);
	const diff = current - first[field]!;
	if (Math.abs(diff) < (digits > 0 ? 0.1 : 1)) return `Steady over ${span}`;
	return `${diff > 0 ? '+' : ''}${diff.toFixed(digits)}${unit} in ${span}`;
}

function formatWindow(seconds: number): string {
	return seconds < 60 ? `${Math.max(1, Math.round(seconds))} s` : `${Math.round(seconds / 60)} min`;
}

/** Averages the window into at most `count` equal time slots, which smooths sensor noise for small charts. */
export function bucketMeans(rows: TelemetryRow[], field: NumericField, count: number): Point[] {
	if (rows.length === 0) return [];
	const start = rows[0].ts;
	const width = (rows[rows.length - 1].ts - start) / count || 1;
	const slots: Array<{ ts: number; sum: number; n: number }> = [];
	for (const row of rows) {
		const value = row[field];
		if (value == null) continue;
		const i = Math.min(count - 1, Math.floor((row.ts - start) / width));
		const slot = (slots[i] ??= { ts: 0, sum: 0, n: 0 });
		slot.ts += row.ts;
		slot.sum += value;
		slot.n += 1;
	}
	return slots.filter(Boolean).map((s) => ({ ts: s.ts / s.n, value: s.sum / s.n }));
}

/** Mean per minute for the last `count` minutes of the window; `null` where a minute has no data. */
export function minuteMeans(
	rows: TelemetryRow[],
	field: NumericField,
	count: number
): Array<{ ts: number; value: number | null }> {
	const end = rows.at(-1)?.ts ?? 0;
	return Array.from({ length: count }, (_, i) => {
		const to = end - (count - 1 - i) * 60;
		const values = rows
			.filter((r) => r.ts > to - 60 && r.ts <= to)
			.map((r) => r[field])
			.filter((v): v is number => v != null);
		return {
			ts: to,
			value: values.length > 0 ? values.reduce((a, b) => a + b, 0) / values.length : null
		};
	});
}

export function conditionCounts(rows: TelemetryRow[]): Partial<Record<Label, number>> {
	const counts: Partial<Record<Label, number>> = {};
	for (const { prediction } of rows) {
		if (prediction) counts[prediction] = (counts[prediction] ?? 0) + 1;
	}
	return counts;
}

/** Fraction of readings per condition, or `null` when nothing was classified. */
export function conditionShares(counts: Partial<Record<Label, number>>): Record<Label, number> | null {
	const total = LABELS.reduce((sum, l) => sum + (counts[l] ?? 0), 0);
	if (total === 0) return null;
	return Object.fromEntries(LABELS.map((l) => [l, (counts[l] ?? 0) / total])) as Record<Label, number>;
}

/** How long the current condition has held; "10+ min" when it already held at the start of the window. */
export function stableFor(rows: TelemetryRow[]): string | null {
	const last = rows.at(-1);
	if (!last?.prediction) return null;
	let start = rows.length - 1;
	while (start > 0 && rows[start - 1].prediction === last.prediction) start -= 1;
	const [amount, unit] = formatWindow(last.ts - rows[start].ts).split(' ');
	return `${amount}${start === 0 ? '+' : ''} ${unit}`;
}

/** Firmware reports e.g. OPEN_CLEAN(180), PART_CLOSE(90), CLOSED_SMOKE(0), MANUAL_OPEN(180). */
export function ventState(raw: string | null | undefined): 'open' | 'partial' | 'closed' | null {
	if (!raw) return null;
	if (raw.startsWith('PART')) return 'partial';
	if (raw.includes('OPEN')) return 'open';
	return raw.includes('CLOSE') ? 'closed' : null;
}

const VENT_CHANGE = { open: 'vent opened', partial: 'vent partly closed', closed: 'vent closed' };

/**
 * Condition and actuator changes inside the window, newest first. Changes in the same reading form one
 * event, because the firmware moves the vent and fan together with the condition.
 */
export function recentEvents(rows: TelemetryRow[], limit = 8): DeviceEvent[] {
	const events: DeviceEvent[] = [];
	for (let i = 1; i < rows.length; i++) {
		const prev = rows[i - 1];
		const row = rows[i];
		const changes: string[] = [];
		let tone = 'tone-info';

		if (prev.mode && row.mode && prev.mode !== row.mode) {
			changes.push(`mode set to ${row.mode}`);
			tone = 'tone-accent';
		}
		if (prev.prediction && row.prediction && prev.prediction !== row.prediction) {
			const rising = LABELS.indexOf(row.prediction) > LABELS.indexOf(prev.prediction);
			if (rising) changes.push(`${row.prediction} reached`);
			else changes.push(`${row.prediction === 'AMAN' ? 'back' : 'eased'} to ${row.prediction}`);
			tone = LABEL_TONE[row.prediction];
		}
		const vent = ventState(row.vent);
		const ventBefore = ventState(prev.vent);
		if (vent && ventBefore && vent !== ventBefore) changes.push(VENT_CHANGE[vent]);
		if (prev.fan != null && row.fan != null && Boolean(prev.fan) !== Boolean(row.fan)) {
			changes.push(row.fan ? 'fan on' : 'fan off');
		}

		if (changes.length > 0) {
			const text = changes.join(', ');
			events.push({ ts: row.ts, text: text[0].toUpperCase() + text.slice(1), tone });
		}
	}
	return events.slice(-limit).reverse();
}
