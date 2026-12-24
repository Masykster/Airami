const CACHE_NAME = 'airami-shell-v2';
// Safe to serve cache-first: hashed build output and static assets. Anything else, such as
// unhashed dev-server modules, would keep showing an old version of the app.
const STATIC_ASSET = /^\/(_app\/immutable|fonts|icons)\//;

self.addEventListener('install', (event) => {
	self.skipWaiting();
	event.waitUntil(
		caches.open(CACHE_NAME).then((cache) => cache.addAll(['/manifest.webmanifest', '/icons/icon.svg']))
	);
});

self.addEventListener('activate', (event) => {
	event.waitUntil(
		caches
			.keys()
			.then((keys) => Promise.all(keys.filter((k) => k !== CACHE_NAME).map((k) => caches.delete(k))))
			.then(() => self.clients.claim())
	);
});

self.addEventListener('fetch', (event) => {
	const url = new URL(event.request.url);
	// Never cache live API, CSV exports, or WebSocket upgrades.
	if (event.request.method !== 'GET' || url.pathname.startsWith('/api') || url.pathname.startsWith('/ws')) {
		return;
	}
	if (event.request.mode === 'navigate') {
		event.respondWith(fetch(event.request).catch(() => caches.match('/index.html')));
		return;
	}
	if (!STATIC_ASSET.test(url.pathname)) return;
	event.respondWith(
		caches.match(event.request).then(
			(cached) =>
				cached ||
				fetch(event.request).then((res) => {
					if (res.ok && url.origin === self.location.origin) {
						const copy = res.clone();
						caches.open(CACHE_NAME).then((cache) => cache.put(event.request, copy));
					}
					return res;
				})
		)
	);
});

self.addEventListener('notificationclick', (event) => {
	event.notification.close();
	event.waitUntil(openStatus());
});

async function openStatus() {
	const [open] = await self.clients.matchAll({ type: 'window' });
	if (!open) return self.clients.openWindow('/status');
	await open.focus();
	if (new URL(open.url).pathname !== '/status') await open.navigate('/status');
}
