import type { ForecastSnapshot, Label, Probabilities, TelemetryRow } from './types';

/** Target readings per example condition. */
const TARGETS: Record<Label, { sg: number; temperature: number; humidity: number }> = {
	AMAN: { sg: 5, temperature: 28.8, humidity: 66 },
	BERESIKO: { sg: 44, temperature: 30.1, humidity: 61 },
	BAHAYA: { sg: 79, temperature: 32.6, humidity: 54 }
};
const NEXT: Record<Label, Label> = { AMAN: 'AMAN', BERESIKO: 'BAHAYA', BAHAYA: 'BERESIKO' };
const ACTUATORS: Record<Label, Pick<TelemetryRow, 'led' | 'vent' | 'fan'>> = {
	AMAN: { led: 'GREEN', vent: 'OPEN_CLEAN(180)', fan: 0 },
	BERESIKO: { led: 'YELLOW', vent: 'PART_CLOSE(90)', fan: 0 },
	BAHAYA: { led: 'RED', vent: 'CLOSED_SMOKE(0)', fan: 1 }
};
/** One pass through the story, in seconds per condition. */
const STORY: Array<[Label, number]> = [
	['AMAN', 9],
	['BERESIKO', 14],
	['BAHAYA', 20],
	['BERESIKO', 8],
	['AMAN', 9]
];
const POINTS = 60;
/** Every real second plays ten seconds of the story, so the 10-minute chart fills quickly. */
const STEP_S = 10;

type Reading = { sg: number; temperature: number; humidity: number; condition: Label };

/**
 * A scripted smoke event that plays only in this browser. It never reaches the server and never
 * triggers a notification.
 */
export class Demo {
	active = $state(false);
	condition = $state<Label>('AMAN');
	private readings = $state<Reading[]>([]);
	private playing = false;
	private elapsed = 0;
	private timer: ReturnType<typeof setInterval> | null = null;

	start() {
		if (this.active) return;
		this.active = true;
		this.playing = true;
		this.elapsed = 0;
		this.condition = 'AMAN';
		this.readings = Array.from({ length: POINTS }, () => ({ ...TARGETS.AMAN, condition: 'AMAN' }));
		this.timer = setInterval(() => this.tick(), 1000);
	}

	stop() {
		this.active = false;
		if (this.timer) clearInterval(this.timer);
		this.timer = null;
	}

	/** Stays on one condition instead of playing the story. */
	show(condition: Label) {
		this.playing = false;
		this.condition = condition;
		this.tick();
	}

	private tick() {
		if (this.playing) {
			this.elapsed += 1;
			let position = this.elapsed % STORY.reduce((sum, [, seconds]) => sum + seconds, 0);
			this.condition = STORY.find(([, seconds]) => (position -= seconds) < 0)![0];
		}
		const last = this.readings[this.readings.length - 1];
		const target = TARGETS[this.condition];
		const toward = (key: 'sg' | 'temperature' | 'humidity', noise: number) =>
			last[key] + (target[key] - last[key]) * 0.5 + (Math.random() - 0.5) * noise;
		this.readings = [
			...this.readings.slice(1),
			{
				sg: Math.max(0, toward('sg', 3)),
				temperature: toward('temperature', 0.2),
				humidity: toward('humidity', 1),
				condition: this.condition
			}
		];
	}

	/** The last 10 minutes of the story, shaped like telemetry. */
	readonly recent: TelemetryRow[] = $derived.by(() => {
		const now = Date.now() / 1000;
		return this.readings.map((r, i) => ({
			...EMPTY_ROW,
			...ACTUATORS[r.condition],
			ts: now - (this.readings.length - 1 - i) * STEP_S,
			temperature: r.temperature,
			humidity: r.humidity,
			sg: r.sg,
			prediction: r.condition
		}));
	});

	readonly forecast: ForecastSnapshot = $derived.by(() => {
		const label = NEXT[this.condition];
		return {
			at_ts: Date.now() / 1000 + 300,
			label,
			confidence: 0.8,
			probabilities: { AMAN: 0.1, BERESIKO: 0.1, BAHAYA: 0.1, [label]: 0.8 } as Probabilities,
			values: { temperature: TARGETS[label].temperature, sg: TARGETS[label].sg }
		};
	});
}

const EMPTY_ROW: TelemetryRow = {
	ts: 0,
	source: 'sim',
	temperature: null,
	humidity: null,
	light: null,
	mq2: null,
	sg: null,
	sd: null,
	st: null,
	sh: null,
	sv: null,
	wrs: null,
	device_status: null,
	led: null,
	vent: null,
	servo_angle: null,
	fan: null,
	mode: null,
	prediction: null,
	confidence: null,
	probabilities: null,
	label: null,
	inference: null,
	engine: null,
	device_model: null
};

/** The example a visitor opens on the status page. */
export const demo = new Demo();
