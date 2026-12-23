/** Coarse duration for status lines: "3 s", "12 min", "5 h", "9 d". */
export function formatDuration(seconds: number): string {
	if (seconds < 90) return `${Math.round(seconds)} s`;
	if (seconds < 90 * 60) return `${Math.round(seconds / 60)} min`;
	if (seconds < 48 * 3600) return `${Math.round(seconds / 3600)} h`;
	return `${Math.round(seconds / 86400)} d`;
}

/** Local wall-clock time, "19:40". */
export function formatClock(ts: number): string {
	return new Date(ts * 1000).toLocaleTimeString('en-GB', {
		hour: '2-digit',
		minute: '2-digit',
		hour12: false
	});
}

/** Local date and time, "20/12/2026, 19:07:17". */
export function formatDateTime(value: number | string): string {
	return new Date(value).toLocaleString('en-GB', { hour12: false });
}

/** "20 Dec" */
export function formatDay(iso: string): string {
	return new Date(iso).toLocaleDateString('en-GB', { day: 'numeric', month: 'short' });
}

export function formatPercent(fraction: number, digits = 0): string {
	return `${(fraction * 100).toFixed(digits)}%`;
}
