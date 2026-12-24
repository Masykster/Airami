/** Light by default; app.html applies a stored dark preference before the first paint. */
class ThemeStore {
	isDark = $state(false);

	init() {
		this.isDark = document.documentElement.classList.contains('dark');
		this.syncBrowserChrome();
	}

	toggle() {
		this.isDark = !this.isDark;
		document.documentElement.classList.toggle('dark', this.isDark);
		this.syncBrowserChrome();
		try {
			localStorage.setItem('airami-theme', this.isDark ? 'dark' : 'light');
		} catch {
			// The choice lasts until the page reloads
		}
	}

	private syncBrowserChrome() {
		const color = getComputedStyle(document.documentElement).getPropertyValue('--chrome').trim();
		document.querySelector('meta[name="theme-color"]')?.setAttribute('content', color);
	}
}

export const theme = new ThemeStore();
