<script lang="ts" generics="Key extends string">
	let {
		label,
		options,
		value,
		disabled = false,
		large = false,
		onselect
	}: {
		label: string;
		options: Array<{ key: Key; label: string; color?: string }>;
		value: Key;
		disabled?: boolean;
		/** Comfortable size for touch, used on the public pages */
		large?: boolean;
		onselect: (key: Key) => void;
	} = $props();
</script>

<div class="well inline-flex w-fit flex-wrap p-[3px]" role="group" aria-label={label}>
	{#each options as option (option.key)}
		<button
			type="button"
			aria-pressed={option.key === value}
			{disabled}
			onclick={() => option.key !== value && onselect(option.key)}
			class="inline-flex items-center gap-1.5 rounded-[9px] font-medium transition-colors {large
				? 'h-10 px-5 text-base'
				: 'px-3 py-1.5 text-xs'} {option.key === value
				? 'bg-[var(--glass-hi)] text-[var(--fg)] shadow-sm'
				: 'text-[var(--muted)] hover:text-[var(--fg)]'}"
		>
			{#if option.color}
				<span class="h-2 w-2 rounded-full" style="background-color: {option.color}"></span>
			{/if}
			{option.label}
		</button>
	{/each}
</div>
