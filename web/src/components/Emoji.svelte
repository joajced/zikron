<script lang="ts">
  let { value }: { value: string } = $props();
  // Windows does not draw regional-indicator emoji as flags. Bundle the picker presets.
  const flags = import.meta.glob('../assets/emoji/*.svg', {
    query: '?raw', import: 'default', eager: true
  }) as Record<string, string>;
  const graphic = $derived(flags['../assets/emoji/' + Array.from(value).map(c => c.codePointAt(0)!.toString(16)).join('_') + '.svg']);
</script>

<span class="emoji-graphic" aria-hidden="true">
  {#if graphic}{@html graphic}{:else}{value}{/if}
</span>

<style>
  .emoji-graphic { display: inline-flex; width: 24px; height: 24px; align-items: center; justify-content: center; vertical-align: middle; font-family: 'Segoe UI Emoji', 'Apple Color Emoji', sans-serif; font-size: 23px; }
  .emoji-graphic :global(svg) { width: 100%; height: 100%; }
</style>
