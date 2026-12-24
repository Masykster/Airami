import { browser } from '$app/environment';

const STORAGE_KEY = 'airami-control-password';

/** Developer password, kept for this browser tab only. */
class AdminStore {
	password = $state(readStored());
	/** True once the server has accepted the password in this visit. */
	unlocked = $state(false);

	unlock(password: string) {
		this.password = password;
		this.unlocked = true;
		if (!password) return;
		try {
			sessionStorage.setItem(STORAGE_KEY, password);
		} catch {
			// Without storage the password lasts until the page reloads
		}
	}

	lock() {
		this.password = '';
		this.unlocked = false;
		try {
			sessionStorage.removeItem(STORAGE_KEY);
		} catch {
			// Nothing was stored
		}
	}
}

function readStored(): string {
	if (!browser) return '';
	try {
		return sessionStorage.getItem(STORAGE_KEY) ?? '';
	} catch {
		return '';
	}
}

export const admin = new AdminStore();
