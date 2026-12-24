<script lang="ts">
	let { href, label }: { href: string; label?: string } = $props();
</script>

<a {href} aria-label={label} class="flex items-center gap-2.5">
	<span class="card grid h-8 w-8 shrink-0 place-items-center rounded-[10px] p-0">
		<svg
			class="h-[17px] w-[17px]"
			viewBox="0 0 24 24"
			fill="none"
			stroke="currentColor"
			stroke-width="2"
			stroke-linecap="round"
			stroke-linejoin="round"
			aria-hidden="true"
		>
			<path d="M4 10h11a3 3 0 1 0-2.8-4" stroke="var(--accent)" />
			<path d="M4 15h15a3 3 0 1 1-2.8 4" />
		</svg>
	</span>
	<span class="text-[17px] font-semibold tracking-tight max-[359px]:sr-only">Airami</span>
</a>
