<script lang="ts">
  const icons = import.meta.glob('../assets/material/*.svg', {
    query: '?raw', import: 'default', eager: true
  }) as Record<string, string>;
  let { name, size = 24 }: { name: string; size?: number } = $props();
</script>

<span class="material-icon" style:width="{size}px" style:height="{size}px" aria-hidden="true">
  {@html icons['../assets/material/' + name + '.svg'] ?? ''}
</span>

<style>
  .material-icon { display: inline-flex; flex: none; vertical-align: middle; }
  .material-icon :global(svg) { width: 100%; height: 100%; fill: currentColor; }
</style>
