import type { Messages } from './id';

/** English copy for the public pages. A missing or extra key fails `bun run check`. */
export const en: Messages = {
	place: 'Airami test room',
	placeNote: 'This status only applies to the room where the device is installed, not to your area.',
	disclaimer: 'Airami is a prototype, not an official instrument. It does not measure PM2.5 or the air quality index.',
	justNow: 'just now',
	retry: 'Try again',

	nav: {
		main: 'Main menu',
		home: 'Airami, front page',
		status: 'Status',
		history: 'History',
		assistant: 'Ask AI',
		guide: 'Guide',
		language: 'Language',
		lightTheme: 'Switch to the light theme',
		darkTheme: 'Switch to the dark theme',
		skip: 'Skip to content'
	},
	footer: {
		about: 'A prototype that watches for indoor smoke.',
		source: 'Code on GitHub',
		developer: 'Developer'
	},

	conditions: {
		AMAN: {
			name: 'Safe',
			title: 'No smoke detected',
			advice: 'You can carry on as usual.',
			mismatch: {
				title: 'Rated safe, but there is smoke',
				advice: 'Find where it comes from now. Leave if you can see smoke or the smell is strong.'
			}
		},
		BERESIKO: {
			name: 'At risk',
			title: 'Smoke or gas is rising',
			advice: 'Find the source now, before it builds up.',
			mismatch: {
				title: 'Something in the room is unusual',
				advice: 'The smoke level is still low, but the temperature, humidity or light has changed. Check the room.'
			}
		},
		BAHAYA: {
			name: 'Danger',
			title: 'High smoke or gas level',
			advice: 'Leave this room and take others with you.',
			mismatch: {
				title: 'The device detects a dangerous situation',
				advice: 'Leave this room first, even though the smoke level does not read high yet. The cause may be heat or a faulty sensor.'
			}
		}
	},

	actions: {
		title: 'What to do',
		first: 'Leave this room now. Help children, older people, pregnant women and people with asthma first.',
		firstInGuide:
			'If the status is Danger, start by leaving the room. Help children, older people, pregnant women and people with asthma first.',
		inside: {
			title: 'Smoke from inside the room',
			hint: 'For example cooking, cigarettes, mosquito coils or a gas leak',
			steps: [
				'Put out the source if it is safe to do so.',
				'Open doors and windows to let the smoke out.',
				'Smell gas? Do not use flames, stoves or electrical switches.'
			]
		},
		outside: {
			title: 'Smoke from outside',
			hint: 'For example haze or burning waste',
			steps: [
				'Close doors and windows.',
				'Move to a room with cleaner air.',
				'Wear a mask if you must go out, ideally an N95.'
			]
		},
		medical: 'Trouble breathing or fainting',
		fire: 'Fire',
		general: 'Other emergencies',
		call: (number) => `Call ${number}`,
		numbersNote: 'These are Indonesian numbers. 112 and 113 do not work in every region, so keep your local number too.'
	},

	status: {
		title: 'Status now',
		updated: (ago) => `Updated ${ago}`,
		connecting: 'Connecting to Airami…',
		connectingHint: 'If this takes long, check your internet connection.',
		unknown: {
			name: 'Not rated yet',
			title: 'The device is sending data, but there is no rating yet',
			advice: 'Wait a moment. This page updates by itself once the rating arrives.'
		},
		offline: {
			name: 'Not connected',
			title: 'The current status is unknown',
			since: (ago) => `The device last sent data ${ago}.`,
			never: 'The device has not sent any data yet.',
			advice: 'This page updates by itself once the device reconnects.',
			last: (condition) => `Last status: ${condition}`
		},
		forecast: {
			title: 'Forecast for 5 minutes from now',
			same: (condition) => `No change expected: ${lower(condition)}`,
			worse: (condition) => `May get worse: ${lower(condition)}`,
			better: (condition) => `Likely to improve: ${lower(condition)}`,
			none: 'Not enough data for a forecast yet'
		},
		readings: 'Device readings',
		temperature: 'Temperature',
		humidity: 'Humidity',
		smoke: 'Smoke level',
		smokeLevels: { low: 'Low', medium: 'Medium', high: 'High' },
		trend: 'Smoke level, last 10 minutes',
		device: {
			title: 'What the device is doing',
			manual: 'Currently set by hand, not automatically.',
			vent: {
				open: { state: 'Vent open', reason: 'Air is exchanged as usual.' },
				partial: { state: 'Vent half closed', reason: 'Limits the smoke coming in from outside.' },
				closed: { state: 'Vent closed', reason: 'Keeps smoke from coming in from outside.' }
			},
			fan: {
				on: { state: 'Fan on', reason: 'Helps to reduce the smoke in the room.' },
				off: { state: 'Fan off', reason: 'Only runs when the status is danger.' }
			}
		},
		notify: {
			title: 'Tell me if it gets worse',
			text: 'Notifications appear while Airami is still open, even in another tab. Phones may pause them while the screen is locked.',
			turnOn: 'Turn on',
			turnOff: 'Turn off',
			blocked: 'Notifications are blocked. Allow them in the site settings of your browser.'
		},
		synthetic: 'This rating uses a model trained on generated data, so do not rely on it yet.',
		whatIsThis: 'What does this status mean?'
	},

	demo: {
		badge: 'Example',
		banner: 'This is an example, not the real status.',
		choose: 'Choose an example status',
		start: 'See an example',
		stop: 'Close example'
	},
	simulation: {
		badge: 'Simulation',
		banner: 'This is simulated data from the developers, not the real status.'
	},

	history: {
		title: 'History',
		intro: 'When there was smoke, and for how long.',
		range: 'Time range',
		ranges: { '24h': '24 hours', '7d': '7 days' },
		clear: 'without smoke',
		monitored: (duration) => `Monitored for ${duration}.`,
		noEpisodes: 'No smoke events.',
		episodeCount: (count) => (count === 1 ? '1 smoke event.' : `${count} smoke events.`),
		mapTitle: 'By hour',
		mapHint: 'Each box is one hour, coloured by the worst status in that hour.',
		noData: 'No data',
		episodes: 'Smoke events',
		episodesHint: 'Only smoke that lasted more than 30 seconds.',
		ongoing: 'Still going on',
		lasted: (duration) => `Lasted ${duration}`,
		averageTemperature: 'Average temperature',
		averageHumidity: 'Average humidity',
		empty: {
			title: 'No data in this range yet',
			text: 'History fills up while the device is on and connected.'
		},
		failed: 'Could not load the history. Check your connection.',
		loading: 'Loading history…'
	},

	assistant: {
		title: 'Ask AI',
		intro: 'Ask about the air in plain language. The AI answers from the readings of the Airami device.',
		caution:
			'AI answers can be wrong and do not replace emergency services. Questions go to an AI provider, so do not include personal details.',
		examples: [
			'Is the air safe right now?',
			'What is the temperature, and what about 5 minutes from now?',
			'What should I do if there is smoke?'
		],
		chat: {
			heading: 'Start with one of these questions',
			placeholder: 'Type a question…',
			inputLabel: 'Question about the air',
			send: 'Send',
			thinking: 'Looking for an answer…',
			clear: 'Start a new conversation'
		},
		limit: (wait) => `You have reached the question limit. Try again in ${wait}.`,
		tooLong: 'That question is too long. Keep it under 600 characters.',
		failed: 'The AI cannot answer right now. Try again in a moment.',
		off: {
			title: 'Ask AI is not available yet',
			text: 'For now, the Guide answers the most common questions.',
			action: 'Open the Guide'
		}
	},

	guide: {
		title: 'Guide',
		intro: 'What each status means and what to do.',
		meaning: 'What the statuses mean',
		smoke: 'If there is smoke',
		smokeIntro: 'What to do depends on where the smoke comes from.',
		questions: 'Common questions',
		faq: [
			{
				question: 'What do low, medium and high smoke levels mean?',
				answer:
					'Airami compares the air now with the clean air when the device was switched on. It is a comparison, not an official unit such as PM2.5 or an air quality index.'
			},
			{
				question: 'How reliable is the 5-minute forecast?',
				answer:
					'It is based on the pattern of the last few minutes. Airami cannot predict sudden events, such as someone lighting a cigarette.'
			},
			{
				question: 'Why does the vent close when there is smoke?',
				answer:
					'Airami is designed for haze from outside, so the vent closes to keep smoke out. If the smoke comes from inside the room, open doors and windows yourself.'
			},
			{
				question: 'What does it mean when the device is not connected?',
				answer:
					'The device is switched off or has no internet. Its lights and alarm still work without internet, but this page does not know the latest status.'
			},
			{
				question: 'Can Airami replace a smoke alarm?',
				answer:
					'No. Airami is a prototype. Keep a smoke alarm installed and follow official air quality sources.'
			},
			{
				question: 'What data is stored about me?',
				answer:
					'There are no accounts. Your language, theme and notification choices are stored only in your browser. Questions to the AI are sent to an AI provider, and your internet address is used briefly to limit the number of questions.'
			}
		],
		sources: 'References (in Indonesian)',
		sourceLinks: [
			{
				label: 'Ministry of Health: limiting the effects of wildfire smoke',
				href: 'https://kemkes.go.id/id/menkes-pakai-masker-dan-pantau-kualitas-udara-untuk-cegah-dampak-asap-karhutla'
			},
			{
				label: 'Ministry of Energy: using LPG safely',
				href: 'https://www.esdm.go.id/id/media-center/arsip-berita/tips-menggunakan-lpg-yang-aman-dan-benar'
			},
			{
				label: 'Ministry of Health: medical emergency line 119',
				href: 'https://www.kemkes.go.id/id/kejadian-gawat-darurat-medik-laporkan-ke-119'
			}
		]
	},

	landing: {
		title: 'Know sooner when there is smoke in the room',
		intro: 'Airami watches smoke, gas, temperature and humidity, then explains the situation in plain language.',
		openStatus: 'See the status now',
		meaning: 'Three colours, easy to understand',
		how: 'How it works',
		steps: [
			{
				title: 'The device reads the air',
				text: 'Sensors check smoke, gas, temperature, humidity and light every few seconds.'
			},
			{
				title: 'The device decides by itself',
				text: 'The rating happens inside the device, so its lights and alarm keep working without internet.'
			},
			{
				title: 'You know what to do',
				text: 'Open Airami to see the status, the steps to take, and a forecast for 5 minutes from now.'
			}
		],
		explore: 'What you can open',
		links: {
			status: 'Safe or not, and what to do',
			history: 'When there was smoke, and for how long',
			assistant: 'Ask about the air in plain language',
			guide: 'What the statuses mean and what to do about smoke'
		},
		limits: 'Good to know',
		limitItems: [
			'Airami is a prototype, not an official instrument. It does not measure PM2.5 or the air quality index.',
			'The status only applies to the room where the device is installed, not to your area.',
			'Airami does not replace a smoke alarm at home.'
		]
	},

	error: {
		notFound: 'Page not found',
		notFoundText: 'The address may be wrong, or the page has moved.',
		other: 'Something went wrong',
		otherText: 'Try reloading this page.'
	},

	alerts: {
		BERESIKO: { title: 'Airami: status At risk', body: 'Check the room now. Open Airami for the steps.' },
		BAHAYA: { title: 'Airami: status Danger', body: 'Leave the room. Open Airami for the next steps.' },
		test: { title: 'Airami notifications are on', body: 'You will be told if the status gets worse.' }
	},

	meta: {
		description:
			'Airami watches for indoor smoke and gas in real time, then explains the situation and what to do about it.'
	}
};

function lower(text: string): string {
	return text.toLowerCase();
}
