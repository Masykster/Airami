import { browser } from '$app/environment';

class AdminAuthStore {
	password = $state('');

	constructor() {
		if (browser) {
			try {
				this.password = sessionStorage.getItem('airami-control-password') ?? '';
			} catch {
				this.password = '';
			}
		}
	}

	set(value: string) {
		this.password = value;
		if (browser) {
			try {
				if (value) sessionStorage.setItem('airami-control-password', value);
				else sessionStorage.removeItem('airami-control-password');
			} catch {
				// ignore storage errors
			}
		}
	}
}

export const admin = new AdminAuthStore();
