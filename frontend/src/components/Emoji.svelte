<script lang="ts">
  import { emojiAsset } from '../lib/emoji';
  import Icon from './Icon.svelte';

  let { value }: { value: string } = $props();
  const asset = $derived(emojiAsset(value));
</script>

<span class="emoji-graphic" aria-hidden="true">
  {#if asset}<img src={asset} alt="" decoding="async" />{:else}<Icon name="cards_stack" />{/if}
</span>

<style>
  .emoji-graphic {
    display: inline-flex;
    width: 24px;
    height: 24px;
    align-items: center;
    justify-content: center;
    vertical-align: middle;
  }
  img {
    width: 100%;
    height: 100%;
    object-fit: contain;
  }
</style>
