<script lang="ts">
	import { admin } from '$lib/admin.svelte';

	let { label = 'Admin password' }: { label?: string } = $props();
</script>

<label class="flex items-center gap-2 text-xs text-[var(--muted)] max-sm:w-full">
	<span class="shrink-0">{label}</span>
	<input
		type="password"
		value={admin.password}
		oninput={(e) => admin.set(e.currentTarget.value)}
		placeholder="Control password"
		class="field w-44 max-sm:w-full"
	/>
</label>
