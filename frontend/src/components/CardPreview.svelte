<script lang="ts">
  import { cardPresentation, sanitize } from '../lib/cardContent';
  import type { Template } from '../lib/api';

  let {
    template,
    fields,
    revealed,
    reserveAnswerSpace = true
  }: {
    template?: Template;
    fields?: Record<string, string>;
    revealed: boolean;
    reserveAnswerSpace?: boolean;
  } = $props();
  const presentation = $derived(cardPresentation(template));
</script>

{#each presentation as field (field.id)}
  {#if reserveAnswerSpace || !field.answer || revealed}
    <div
      class="card-field"
      class:answer={field.separator}
      class:concealed={field.answer && !revealed}
    >
      <div class="card-html" dir="auto">
        {#if fields}{@html sanitize(fields[field.id] ?? '')}{:else}({field.name}){/if}
      </div>
    </div>
  {/if}
{/each}

<style>
  .concealed {
    visibility: hidden;
  }
</style>
