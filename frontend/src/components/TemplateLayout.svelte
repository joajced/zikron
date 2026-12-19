<script lang="ts">
  import { Button, Card, Tabs } from 'm3-svelte';
  import Icon from './Icon.svelte';
  import CardPreview from './CardPreview.svelte';
  import { cardPresentation, loadPreviewCard } from '../lib/cardContent';
  import type { Card as Flashcard, Template } from '../lib/api';

  let {
    template,
    visible,
    showPanel,
    compact
  }: { template: Template; visible: boolean; showPanel: boolean; compact: boolean } = $props();
  const tabs = [
    { name: 'Front', value: 'front' },
    { name: 'Back', value: 'back' },
    { name: 'Styling', value: 'styling' }
  ];
  let tab = $state('front');
  let stylingBack = $state(false);
  let sample = $state<Flashcard | null>(null);
  let status = $state<'loading' | 'ready' | 'error'>('loading');
  let retry = $state(0);
  let dialogOpen = $state(false);
  let previewDialog: HTMLDialogElement;
  let revealed = $state(false);
  let previewButton: HTMLButtonElement | undefined;
  const showingBack = $derived(tab === 'back' || (tab === 'styling' && stylingBack));
  const presentation = $derived(cardPresentation(template));
  const sideFields = $derived(presentation.filter(field => field.answer === (tab === 'back')));
  const hasAnswer = $derived(presentation.some(field => field.answer));

  $effect(() => {
    if (!visible) {
      dialogOpen = false;
      return;
    }
    const templateId = template.id;
    void retry;
    const controller = new AbortController();
    const { signal } = controller;
    status = 'loading';
    sample = null;
    void loadPreviewCard(templateId, signal)
      .then(card => {
        if (signal.aborted) return;
        sample = card;
        status = 'ready';
      })
      .catch(() => {
        if (!signal.aborted) status = 'error';
      });
    return () => controller.abort();
  });

  $effect(() => {
    if (dialogOpen) previewDialog.showModal();
    else if (previewDialog.open) previewDialog.close();
  });

  function changeTab(event: Event & { currentTarget: HTMLInputElement }) {
    if (event.currentTarget.value !== 'styling') stylingBack = event.currentTarget.value === 'back';
  }

  export function openPreview(event: MouseEvent) {
    if (event.currentTarget instanceof HTMLButtonElement) previewButton = event.currentTarget;
    revealed = showingBack;
    dialogOpen = true;
  }

  function closePreview() {
    dialogOpen = false;
    if (visible) previewButton?.focus({ preventScroll: true });
  }

  function advancePreview() {
    if (hasAnswer && !revealed && status === 'ready') revealed = true;
    else dialogOpen = false;
  }

  function previewKey(event: KeyboardEvent) {
    if (
      event.code !== 'Space' ||
      event.repeat ||
      event.ctrlKey ||
      event.altKey ||
      event.metaKey ||
      (event.target instanceof Element &&
        event.target.closest('button, a, input, textarea, select, [contenteditable]'))
    )
      return;
    event.preventDefault();
    advancePreview();
  }
</script>

{#snippet preview(back: boolean)}
  {#if status === 'loading'}
    <p class="muted" role="status">Loading preview…</p>
  {:else if status === 'error'}
    <div class="preview-error">
      <p class="muted" role="status">Could not load the sample card.</p>
      <Button variant="text" onclick={() => retry++}>Retry</Button>
    </div>
  {:else}
    <CardPreview {template} fields={sample?.fields} revealed={back} reserveAnswerSpace={false} />
  {/if}
{/snippet}

<section aria-label="Layout" hidden={!showPanel}>
  <Card variant="outlined">
    {#if !compact}
      <header class="layout-header editor-header">
        <h3>Layout</h3>
        <div class="layout-actions">
          <Button variant="outlined" iconType="left" onclick={openPreview}>
            <Icon name="visibility" size={20} /> Preview
          </Button>
          <Button variant="tonal" iconType="left" disabled title="Custom layout editing is unavailable">
            <Icon name="edit" size={20} /> Edit layout
          </Button>
        </div>
      </header>
    {/if}

    <div class="layout-body">
      <div class="layout-panes">
        <div class="layout-inspector">
          <div role="group" aria-label="Layout sections">
            <Tabs secondary items={tabs} bind:tab onchange={changeTab} />
          </div>
          <div class="layout-fields">
            {#if tab === 'styling'}
              <p class="muted">Uses Zikron’s default card styling.</p>
            {:else if sideFields.length}
              <ul aria-label={tab === 'front' ? 'Front fields' : 'Back fields'}>
                {#each sideFields as field (field.id)}
                  <li><bdi>{field.name}</bdi></li>
                {/each}
              </ul>
            {:else}
              <p class="muted">No fields on this side.</p>
            {/if}
          </div>
        </div>
        <section class="layout-inline-preview" aria-label="Card preview">
          <h4>Preview</h4>
          {@render preview(showingBack)}
        </section>
      </div>
    </div>
  </Card>
</section>

<dialog
  id="template-layout-preview"
  class="study-panel"
  aria-labelledby="template-preview-title"
  bind:this={previewDialog}
  onclose={closePreview}
  onkeydown={previewKey}
>
  <header class="study-header">
    <h2 id="template-preview-title">Card preview</h2>
    <Button
      variant="text"
      iconType="full"
      aria-label="Close preview"
      title="Close preview"
      onclick={() => {
        dialogOpen = false;
      }}><Icon name="close" size={22} /></Button
    >
  </header>
  <div class="study-content">{@render preview(revealed)}</div>
  <footer class="study-footer">
    <div class="study-rating-controls">
      <Button type="button" autofocus aria-keyshortcuts="Space" onclick={advancePreview}>
        {status === 'ready' && hasAnswer && !revealed ? 'Show answer' : 'Close'}
      </Button>
    </div>
  </footer>
</dialog>

<style>
  .layout-header,
  .layout-actions {
    display: flex;
    flex-wrap: wrap;
    align-items: center;
    gap: 8px;
  }
  .layout-header {
    flex: none;
    min-height: 64px;
    border-bottom: 1px solid var(--m3c-outline-variant);
  }
  .layout-header h3 {
    @apply --m3-title-medium;
    margin: 0;
  }
  .layout-actions {
    margin-inline-start: auto;
  }
  .layout-body {
    container-type: inline-size;
    display: flex;
    flex: 1;
    min-height: 0;
  }
  .layout-panes {
    display: grid;
    grid-template-columns: minmax(0, 1fr);
    flex: 1;
    min-width: 0;
  }
  .layout-inspector {
    display: flex;
    flex-direction: column;
    min-width: 0;
    min-height: 0;
  }
  .layout-inspector > div:first-child > :global(.m3-container) {
    background: transparent;
  }
  .layout-inspector :global(input + label) {
    min-width: 0;
    padding-inline: 8px;
  }
  .layout-fields,
  .layout-inline-preview {
    padding: 16px;
    overflow: auto;
  }
  .layout-fields ul {
    margin: 0;
    padding-inline-start: 20px;
  }
  .layout-fields li {
    padding-block: 4px;
    overflow-wrap: anywhere;
  }
  .layout-inline-preview {
    display: none;
    min-width: 0;
    min-height: 0;
  }
  .layout-inline-preview h4 {
    @apply --m3-label-large;
    margin: 0 0 12px;
    color: var(--m3c-on-surface-variant);
  }
  .layout-inline-preview :global(.card-field) {
    padding-block: 12px;
  }
  .layout-inline-preview :global(.card-html) {
    font-size: 18px;
  }
  .preview-error {
    display: flex;
    flex-wrap: wrap;
    align-items: center;
    gap: 8px;
  }
  #template-layout-preview {
    position: fixed;
    inset: var(--workspace-top) 0 auto var(--sidebar-width);
    margin: 0 auto;
    width: min(
      var(--content-width),
      calc(100% - var(--sidebar-width) - 2 * var(--workspace-inline-padding))
    );
    max-width: none;
    max-height: calc(100dvh - var(--workspace-top));
    padding: 0;
    overflow: hidden;
    color: var(--m3c-on-surface);
  }
  #template-layout-preview:not([open]) {
    display: none;
  }
  #template-layout-preview::backdrop {
    background: --translucent(var(--m3c-scrim), 0.3);
  }

  @media (max-width: 600px) {
    #template-layout-preview {
      inset-block-start: 0;
      width: 100%;
      max-height: none;
    }
  }

  @media (min-width: 1001px) {
    @container (min-width: 560px) {
      .layout-panes {
        grid-template-columns: minmax(0, 1fr) minmax(0, 1fr);
      }
      .layout-inline-preview {
        display: block;
        border-inline-start: 1px solid var(--m3c-outline-variant);
      }
    }
  }
</style>
