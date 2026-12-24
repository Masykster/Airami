/** Indonesian copy for the public pages. `en.ts` must have the same shape. */
export const id = {
	place: 'Ruang uji Airami',
	placeNote: 'Status ini hanya berlaku di ruangan tempat alat dipasang, bukan di daerah Anda.',
	disclaimer: 'Airami masih prototipe, bukan alat ukur resmi. Alat ini tidak mengukur PM2,5 atau ISPU.',
	justNow: 'baru saja',
	retry: 'Coba lagi',

	nav: {
		main: 'Menu utama',
		home: 'Airami, halaman depan',
		status: 'Kondisi',
		history: 'Riwayat',
		assistant: 'Tanya AI',
		guide: 'Panduan',
		language: 'Bahasa',
		lightTheme: 'Ganti ke tema terang',
		darkTheme: 'Ganti ke tema gelap',
		skip: 'Langsung ke isi halaman'
	},
	footer: {
		about: 'Prototipe pemantau asap di dalam ruangan.',
		source: 'Kode di GitHub',
		developer: 'Developer'
	},

	/**
	 * The classifier also weighs temperature, humidity and light, so its status can disagree with the
	 * smoke level shown next to it. `mismatch` replaces the text in that case.
	 */
	conditions: {
		AMAN: {
			name: 'Aman',
			title: 'Tidak ada asap terdeteksi',
			advice: 'Anda bisa beraktivitas seperti biasa.',
			mismatch: {
				title: 'Dinilai aman, tetapi ada asap',
				advice: 'Cari sumbernya sekarang. Keluar kalau asapnya terlihat atau baunya kuat.'
			}
		},
		BERESIKO: {
			name: 'Berisiko',
			title: 'Asap atau gas mulai naik',
			advice: 'Cari sumbernya sekarang, sebelum bertambah banyak.',
			mismatch: {
				title: 'Ada yang tidak biasa di ruangan',
				advice: 'Tingkat asap masih rendah, tetapi suhu, kelembapan, atau cahayanya berubah. Periksa ruangannya.'
			}
		},
		BAHAYA: {
			name: 'Bahaya',
			title: 'Asap atau gas tinggi',
			advice: 'Keluar dari ruangan ini dan ajak orang lain.',
			mismatch: {
				title: 'Alat mendeteksi kondisi berbahaya',
				advice: 'Keluar dulu dari ruangan ini, walau tingkat asap belum terbaca tinggi. Penyebabnya bisa suhu atau sensor yang bermasalah.'
			}
		}
	},

	actions: {
		title: 'Yang perlu dilakukan',
		first: 'Keluar dari ruangan ini sekarang. Dahulukan anak, lansia, ibu hamil, dan orang dengan asma.',
		firstInGuide:
			'Kalau statusnya Bahaya, keluar dulu dari ruangan. Dahulukan anak, lansia, ibu hamil, dan orang dengan asma.',
		inside: {
			title: 'Asap dari dalam ruangan',
			hint: 'Misalnya masakan, rokok, obat nyamuk, atau gas bocor',
			steps: [
				'Matikan sumbernya kalau aman dilakukan.',
				'Buka pintu dan jendela supaya asap keluar.',
				'Tercium bau gas? Jangan nyalakan api, kompor, atau saklar listrik.'
			]
		},
		outside: {
			title: 'Asap dari luar',
			hint: 'Misalnya kabut asap atau bakaran sampah',
			steps: [
				'Tutup pintu dan jendela.',
				'Pindah ke ruangan yang udaranya lebih bersih.',
				'Pakai masker kalau harus keluar, sebaiknya N95.'
			]
		},
		medical: 'Sesak napas atau pingsan',
		fire: 'Kebakaran',
		general: 'Darurat lain',
		call: (number: string) => `Telepon ${number}`,
		numbersNote: 'Layanan 112 dan 113 belum tersedia di semua daerah. Simpan juga nomor darurat setempat.'
	},

	status: {
		title: 'Kondisi sekarang',
		updated: (ago: string) => `Diperbarui ${ago}`,
		connecting: 'Menghubungkan ke Airami…',
		connectingHint: 'Kalau terlalu lama, periksa koneksi internet Anda.',
		unknown: {
			name: 'Belum bisa dinilai',
			title: 'Alat mengirim data, tetapi belum ada hasil penilaian',
			advice: 'Tunggu sebentar. Halaman ini berubah sendiri begitu hasilnya masuk.'
		},
		offline: {
			name: 'Tidak terhubung',
			title: 'Kondisi sekarang belum bisa diketahui',
			since: (ago: string) => `Alat terakhir mengirim data ${ago}.`,
			never: 'Alat belum pernah mengirim data.',
			advice: 'Halaman ini berubah sendiri begitu alat tersambung lagi.',
			last: (condition: string) => `Kondisi terakhir: ${condition}`
		},
		forecast: {
			title: 'Perkiraan 5 menit lagi',
			same: (condition: string) => `Kemungkinan tetap ${condition.toLowerCase()}`,
			worse: (condition: string) => `Bisa memburuk jadi ${condition.toLowerCase()}`,
			better: (condition: string) => `Kemungkinan membaik jadi ${condition.toLowerCase()}`,
			none: 'Belum cukup data untuk memperkirakan'
		},
		readings: 'Bacaan alat',
		temperature: 'Suhu',
		humidity: 'Kelembapan',
		smoke: 'Tingkat asap',
		smokeLevels: { low: 'Rendah', medium: 'Sedang', high: 'Tinggi' },
		trend: 'Tingkat asap, 10 menit terakhir',
		device: {
			title: 'Yang sedang dilakukan alat',
			manual: 'Sedang diatur manual oleh pengelola, bukan otomatis.',
			vent: {
				open: { state: 'Ventilasi terbuka', reason: 'Udara berganti seperti biasa.' },
				partial: { state: 'Ventilasi setengah tertutup', reason: 'Mengurangi asap yang masuk dari luar.' },
				closed: { state: 'Ventilasi tertutup', reason: 'Menahan asap supaya tidak masuk dari luar.' }
			},
			fan: {
				on: { state: 'Kipas menyala', reason: 'Membantu mengurangi asap di ruangan.' },
				off: { state: 'Kipas mati', reason: 'Baru menyala saat kondisi bahaya.' }
			}
		},
		notify: {
			title: 'Beri tahu saya kalau memburuk',
			text: 'Notifikasi muncul selama Airami masih terbuka, termasuk di tab lain. Di HP, browser bisa menghentikannya saat layar terkunci.',
			turnOn: 'Aktifkan',
			turnOff: 'Matikan',
			blocked: 'Notifikasi diblokir. Izinkan lewat pengaturan situs di browser Anda.'
		},
		synthetic: 'Penilaian ini memakai model yang dilatih dengan data buatan, jadi belum bisa diandalkan.',
		whatIsThis: 'Apa arti status ini?'
	},

	demo: {
		badge: 'Contoh',
		banner: 'Ini contoh, bukan kondisi sebenarnya.',
		choose: 'Pilih kondisi contoh',
		start: 'Lihat contoh',
		stop: 'Tutup contoh'
	},
	simulation: {
		badge: 'Simulasi',
		banner: 'Ini data simulasi dari pengembang, bukan kondisi sebenarnya.'
	},

	history: {
		title: 'Riwayat',
		intro: 'Kapan ada asap, dan berapa lama.',
		range: 'Rentang waktu',
		ranges: { '24h': '24 jam', '7d': '7 hari' },
		clear: 'tanpa asap',
		monitored: (duration: string) => `Dipantau selama ${duration}.`,
		noEpisodes: 'Tidak ada kejadian asap.',
		episodeCount: (count: number) => `${count} kejadian asap.`,
		mapTitle: 'Per jam',
		mapHint: 'Setiap kotak adalah satu jam. Warnanya mengikuti kondisi terburuk pada jam itu.',
		noData: 'Tidak ada data',
		episodes: 'Kejadian asap',
		episodesHint: 'Hanya asap yang bertahan lebih dari 30 detik.',
		ongoing: 'Masih berlangsung',
		lasted: (duration: string) => `Selama ${duration}`,
		averageTemperature: 'Suhu rata-rata',
		averageHumidity: 'Kelembapan rata-rata',
		empty: {
			title: 'Belum ada data dalam rentang ini',
			text: 'Riwayat terisi selama alat menyala dan terhubung.'
		},
		failed: 'Riwayat tidak bisa dimuat. Periksa internet Anda.',
		loading: 'Memuat riwayat…'
	},

	assistant: {
		title: 'Tanya AI',
		intro: 'Tanyakan kondisi udara dengan bahasa sehari-hari. AI menjawab dari data alat Airami.',
		caution:
			'Jawaban AI bisa keliru dan bukan pengganti layanan darurat. Pertanyaan dikirim ke penyedia AI, jadi jangan tulis data pribadi.',
		examples: [
			'Apakah udaranya aman sekarang?',
			'Berapa suhunya, dan bagaimana 5 menit lagi?',
			'Apa yang harus saya lakukan kalau ada asap?'
		],
		chat: {
			heading: 'Mulai dari salah satu pertanyaan ini',
			placeholder: 'Tulis pertanyaan…',
			inputLabel: 'Pertanyaan tentang kondisi udara',
			send: 'Kirim',
			thinking: 'Sedang mencari jawaban…',
			clear: 'Mulai percakapan baru'
		},
		limit: (wait: string) => `Batas pertanyaan sudah tercapai. Coba lagi dalam ${wait}.`,
		tooLong: 'Pertanyaannya terlalu panjang. Persingkat jadi di bawah 600 huruf.',
		failed: 'AI sedang tidak bisa menjawab. Coba lagi sebentar lagi.',
		off: {
			title: 'Tanya AI belum aktif',
			text: 'Sementara ini, jawaban untuk pertanyaan umum ada di Panduan.',
			action: 'Buka Panduan'
		}
	},

	guide: {
		title: 'Panduan',
		intro: 'Arti setiap status dan apa yang perlu dilakukan.',
		meaning: 'Arti status',
		smoke: 'Kalau ada asap',
		smokeIntro: 'Langkahnya berbeda, tergantung asapnya datang dari mana.',
		questions: 'Pertanyaan umum',
		faq: [
			{
				question: 'Apa arti tingkat asap rendah, sedang, dan tinggi?',
				answer:
					'Airami membandingkan udara sekarang dengan udara bersih saat alat baru dinyalakan. Jadi ini perbandingan, bukan satuan resmi seperti PM2,5 atau ISPU.'
			},
			{
				question: 'Seberapa bisa dipercaya perkiraan 5 menit?',
				answer:
					'Perkiraan dibuat dari pola beberapa menit terakhir. Airami tidak bisa menebak kejadian mendadak, misalnya orang yang tiba-tiba menyalakan rokok.'
			},
			{
				question: 'Kenapa ventilasi alat menutup saat ada asap?',
				answer:
					'Airami dirancang untuk kabut asap dari luar, jadi ventilasi menutup supaya asap tidak masuk. Kalau asapnya dari dalam ruangan, buka pintu dan jendela sendiri.'
			},
			{
				question: 'Apa artinya kalau alat tidak terhubung?',
				answer:
					'Alat sedang mati atau tidak mendapat internet. Lampu dan alarm di alat tetap bekerja tanpa internet, tetapi halaman ini tidak tahu kondisi terbarunya.'
			},
			{
				question: 'Apakah Airami bisa menggantikan alarm asap?',
				answer:
					'Tidak. Airami masih prototipe. Tetap pasang alarm asap dan pantau kualitas udara dari sumber resmi pemerintah.'
			},
			{
				question: 'Data apa yang disimpan tentang saya?',
				answer:
					'Tidak ada akun. Pilihan bahasa, tema, dan notifikasi hanya tersimpan di browser Anda. Pertanyaan ke AI dikirim ke penyedia AI untuk dijawab, dan alamat internet Anda dipakai sementara untuk membatasi jumlah pertanyaan.'
			}
		],
		sources: 'Rujukan',
		sourceLinks: [
			{
				label: 'Kementerian Kesehatan: cegah dampak asap karhutla',
				href: 'https://kemkes.go.id/id/menkes-pakai-masker-dan-pantau-kualitas-udara-untuk-cegah-dampak-asap-karhutla'
			},
			{
				label: 'Kementerian ESDM: aman memakai LPG',
				href: 'https://www.esdm.go.id/id/media-center/arsip-berita/tips-menggunakan-lpg-yang-aman-dan-benar'
			},
			{
				label: 'Kementerian Kesehatan: layanan darurat medis 119',
				href: 'https://www.kemkes.go.id/id/kejadian-gawat-darurat-medik-laporkan-ke-119'
			}
		]
	},

	landing: {
		title: 'Tahu lebih cepat saat ada asap di ruangan',
		intro: 'Airami memantau asap, gas, suhu, dan kelembapan, lalu menjelaskan kondisinya dengan bahasa sederhana.',
		openStatus: 'Lihat kondisi sekarang',
		meaning: 'Tiga warna, mudah dipahami',
		how: 'Cara kerjanya',
		steps: [
			{
				title: 'Alat membaca udara',
				text: 'Sensor memeriksa asap, gas, suhu, kelembapan, dan cahaya setiap beberapa detik.'
			},
			{
				title: 'Alat menilai sendiri',
				text: 'Penilaian dilakukan di dalam alat, jadi lampu dan alarmnya tetap bekerja walau internet mati.'
			},
			{
				title: 'Anda tahu harus apa',
				text: 'Buka Airami untuk melihat statusnya, langkah yang perlu dilakukan, dan perkiraan 5 menit lagi.'
			}
		],
		explore: 'Yang bisa Anda buka',
		links: {
			status: 'Aman atau tidak, dan apa yang perlu dilakukan',
			history: 'Kapan ada asap, dan berapa lama',
			assistant: 'Tanya kondisi udara dengan bahasa sehari-hari',
			guide: 'Arti status dan langkah saat ada asap'
		},
		limits: 'Yang perlu Anda tahu',
		limitItems: [
			'Airami masih prototipe, bukan alat ukur resmi. Alat ini tidak mengukur PM2,5 atau ISPU.',
			'Status hanya berlaku di ruangan tempat alat dipasang, bukan di daerah Anda.',
			'Airami tidak menggantikan alarm asap di rumah.'
		]
	},

	error: {
		notFound: 'Halaman tidak ditemukan',
		notFoundText: 'Alamatnya mungkin salah, atau halamannya sudah dipindah.',
		other: 'Terjadi kesalahan',
		otherText: 'Coba muat ulang halaman ini.'
	},

	alerts: {
		BERESIKO: { title: 'Airami: status Berisiko', body: 'Periksa ruangannya sekarang. Buka Airami untuk langkahnya.' },
		BAHAYA: { title: 'Airami: status Bahaya', body: 'Keluar dari ruangan. Buka Airami untuk langkah berikutnya.' },
		test: { title: 'Notifikasi Airami aktif', body: 'Anda akan diberi tahu kalau kondisi memburuk.' }
	},

	meta: {
		description:
			'Airami memantau asap dan gas di dalam ruangan secara langsung, lalu menjelaskan kondisinya dan apa yang perlu dilakukan.'
	}
};

export type Messages = typeof id;
