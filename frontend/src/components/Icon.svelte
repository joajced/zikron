<script lang="ts">
  import { Icon as MaterialIcon } from 'm3-svelte';
  import { materialIcon } from '../lib/materialIcons';
  let {
    name,
    size = 24,
    filled = false
  }: { name: string; size?: number; filled?: boolean } = $props();
</script>

<span class="material-icon" style:width="{size}px" style:height="{size}px" aria-hidden="true">
  <MaterialIcon icon={materialIcon(name, filled)} {size} />
</span>

<style>
  .material-icon {
    display: inline-flex;
    flex: none;
    vertical-align: middle;
    pointer-events: none;
  }
</style>
