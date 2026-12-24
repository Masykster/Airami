import { en } from './en';
import { id, type Messages } from './id';

export type Locale = 'id' | 'en';
export type { Messages };

const MESSAGES: Record<Locale, Messages> = { id, en };
const TAGS: Record<Locale, string> = { id: 'id-ID', en: 'en-GB' };
const STORAGE_KEY = 'airami-language';
/** A reading this fresh is current; counting its seconds would only make the text restless. */
const JUST_NOW_S = 15;

/** Language of the public pages: Indonesian unless the visitor chose English. */
class I18n {
	locale = $state<Locale>('id');
	readonly t = $derived(MESSAGES[this.locale]);
	private readonly tag = $derived(TAGS[this.locale]);

	/** Call once in the browser. Pages are prerendered in Indonesian. */
	init() {
		try {
			if (localStorage.getItem(STORAGE_KEY) === 'en') this.apply('en');
		} catch {
			// Stay with Indonesian
		}
		document.documentElement.classList.remove('translating');
	}

	set(locale: Locale) {
		this.apply(locale);
		try {
			localStorage.setItem(STORAGE_KEY, locale);
		} catch {
			// The choice lasts until the page reloads
		}
	}

	private apply(locale: Locale) {
		this.locale = locale;
		document.documentElement.lang = locale;
	}

	/** "3 menit yang lalu" */
	ago(seconds: number): string {
		if (seconds < JUST_NOW_S) return this.t.justNow;
		const { value, unit } = coarse(seconds);
		return new Intl.RelativeTimeFormat(this.tag).format(-value, unit);
	}

	/** "8 menit" */
	duration(seconds: number): string {
		const { value, unit } = coarse(seconds);
		return new Intl.NumberFormat(this.tag, { style: 'unit', unit, unitDisplay: 'long' }).format(value);
	}

	/** "19.40" */
	time(ts: number): string {
		return new Date(ts * 1000).toLocaleTimeString(this.tag, { hour: '2-digit', minute: '2-digit' });
	}

	/** "Senin, 21 Desember" */
	day(ts: number, style: 'long' | 'short' = 'long'): string {
		return new Date(ts * 1000).toLocaleDateString(
			this.tag,
			style === 'long' ? { weekday: 'long', day: 'numeric', month: 'long' } : { weekday: 'short', day: 'numeric' }
		);
	}

	number(value: number, digits = 0): string {
		return value.toLocaleString(this.tag, { minimumFractionDigits: digits, maximumFractionDigits: digits });
	}
}

function coarse(seconds: number): { value: number; unit: 'second' | 'minute' | 'hour' | 'day' } {
	if (seconds < 60) return { value: Math.round(seconds), unit: 'second' };
	if (seconds < 90 * 60) return { value: Math.round(seconds / 60), unit: 'minute' };
	if (seconds < 48 * 3600) return { value: Math.round(seconds / 3600), unit: 'hour' };
	return { value: Math.round(seconds / 86400), unit: 'day' };
}

export const i18n = new I18n();
