<script lang="ts">
  import { Menu } from 'm3-svelte';
  import Icon from './Icon.svelte';

  let {
    label,
    options,
    value = $bindable(),
    disabled = false,
    inlineLabel = false,
    onchange
  }: {
    label: string;
    options: { value: string; text: string }[];
    value: string;
    disabled?: boolean;
    inlineLabel?: boolean;
    onchange?: (value: string) => void;
  } = $props();

  const id = $props.id();
  const nativePopovers = CSS.supports('selector(:popover-open)');
  let trigger = $state<HTMLButtonElement>();
  let popup = $state<HTMLDivElement>();
  let expanded = $state(false);
  const labelText = $derived(
    options.find(option => option.value === value)?.text ?? 'Select an option'
  );

  function close() {
    if (popup?.matches(':popover-open')) popup.hidePopover();
  }

  function focusOption(index: number) {
    popup?.querySelectorAll<HTMLButtonElement>('button')[index]?.focus();
  }

  function position(event: ToggleEvent) {
    expanded = event.newState === 'open';
    if (!expanded || !trigger || !popup) return;
    const anchor = trigger.getBoundingClientRect();
    const below = window.innerHeight - anchor.bottom - 8;
    const above = anchor.top - 8;
    popup.style.width = anchor.width + 'px';
    popup.style.maxHeight = '';
    const opensUp = popup.offsetHeight > below && above > below;
    popup.style.maxHeight = Math.max(0, opensUp ? above : below) + 'px';
    popup.style.left = anchor.left + 'px';
    popup.style.top = (opensUp ? anchor.top - popup.offsetHeight : anchor.bottom) + 'px';
    popup.style.visibility = 'visible';
    focusOption(
      Math.max(
        0,
        options.findIndex(option => option.value === value)
      )
    );
  }

  function onTriggerKey(event: KeyboardEvent) {
    if (event.key !== 'ArrowDown' && event.key !== 'ArrowUp') return;
    event.preventDefault();
    if (!popup?.matches(':popover-open')) popup?.showPopover();
  }

  function onOptionKey(event: KeyboardEvent) {
    const buttons = [...(popup?.querySelectorAll<HTMLButtonElement>('button') ?? [])];
    if (!buttons.length) return;
    const current = buttons.findIndex(button => button === event.target);
    let next: number;
    switch (event.key) {
      case 'Home':
        next = 0;
        break;
      case 'End':
        next = buttons.length - 1;
        break;
      case 'ArrowDown':
        next = (current + 1) % buttons.length;
        break;
      case 'ArrowUp':
        next = (current - 1 + buttons.length) % buttons.length;
        break;
      default:
        return;
    }
    event.preventDefault();
    focusOption(next);
  }

  function choose(next: string) {
    close();
    trigger?.focus({ preventScroll: true });
    if (value === next) return;
    value = next;
    onchange?.(next);
  }
</script>

<svelte:window onresize={close} onscroll={close} />
<div class="field" class:inline-label={inlineLabel}>
  <label id={id + '-label'} for={id}>{label}</label>
  <div class="control">
    {#if !nativePopovers}
      <select
        {id}
        class="native-select"
        {disabled}
        {value}
        onchange={event => choose(event.currentTarget.value)}
      >
        {#each options as option (option.value)}
          <option value={option.value}>{option.text}</option>
        {/each}
      </select>
    {:else}
      <button
        {id}
        bind:this={trigger}
        type="button"
        class="trigger m3-layer"
        {disabled}
        aria-labelledby={id + '-label ' + id + '-value'}
        aria-haspopup="listbox"
        aria-expanded={expanded}
        aria-controls={id + '-options'}
        popovertarget={id + '-options'}
        onkeydown={onTriggerKey}
      >
        <span class="value" id={id + '-value'}><bdi>{labelText}</bdi></span>
        <span class="arrow" class:expanded><Icon name="arrow_drop_down" /></span>
      </button>
      <div
        class="popup"
        id={id + '-options'}
        bind:this={popup}
        popover="auto"
        role="listbox"
        aria-labelledby={id + '-label'}
        tabindex="-1"
        onbeforetoggle={event => {
          if (event.newState === 'open') event.currentTarget.style.visibility = 'hidden';
        }}
        ontoggle={position}
        onkeydown={onOptionKey}
        onfocusout={event => {
          if (
            event.relatedTarget instanceof Node &&
            !event.currentTarget.contains(event.relatedTarget) &&
            event.relatedTarget !== trigger
          )
            close();
        }}
      >
        <Menu>
          {#each options as option (option.value)}
            <button
              type="button"
              role="option"
              class="option m3-layer"
              aria-selected={value === option.value}
              tabindex="-1"
              onclick={() => choose(option.value)}><bdi>{option.text}</bdi></button
            >
          {/each}
        </Menu>
      </div>
    {/if}
  </div>
</div>

<style>
  .field {
    display: grid;
    gap: 8px;
    min-inline-size: 0;
  }
  .field.inline-label {
    grid-template-columns: 1fr minmax(0, 14rem);
    align-items: center;
    gap: 12px;
  }
  .control {
    min-inline-size: 0;
  }
  label {
    color: var(--m3c-on-surface-variant);
  }
  .native-select {
    width: 100%;
    min-height: 56px;
    padding-inline: 16px;
    font-size: 16px;
    border: 1px solid var(--m3c-outline);
    border-radius: var(--m3-field-outlined-shape, 4px);
    background: var(--m3v-background, var(--m3c-surface));
    color: var(--m3c-on-surface);
  }
  .trigger {
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 12px;
    inline-size: 100%;
    min-block-size: 56px;
    padding-inline: 16px;
    border: 1px solid var(--m3c-outline);
    border-radius: var(--m3-field-outlined-shape, 4px);
    background: transparent;
    color: var(--m3c-on-surface);
    cursor: pointer;
  }
  .trigger:disabled {
    opacity: 0.38;
    cursor: default;
  }
  .value {
    overflow: hidden;
    text-overflow: ellipsis;
    white-space: nowrap;
  }
  .arrow {
    display: flex;
    flex: none;
    color: var(--m3c-on-surface-variant);
  }
  .arrow.expanded {
    transform: rotate(180deg);
  }
  .popup {
    position: fixed;
    inset: auto;
    margin: 0;
    padding: 0;
    border: 0;
    overflow: auto;
    border-radius: var(--m3-menu-shape, 4px);
    box-shadow: var(--m3-elevation-2);
    background: var(--m3c-surface-container);
    color: var(--m3c-on-surface);
    visibility: hidden;
  }
  .popup > :global(.m3-container) {
    min-inline-size: 0;
    max-inline-size: none;
    box-shadow: none;
  }
  .option {
    @apply --m3-label-large;
    display: block;
    min-block-size: 48px;
    padding: 8px 12px;
    border: 0;
    background: transparent;
    color: inherit;
    text-align: start;
    overflow-wrap: anywhere;
    cursor: pointer;
  }
  .option[aria-selected='true'] {
    background: var(--m3c-primary-container);
    color: var(--m3c-on-primary-container);
  }
  .option:focus-visible {
    outline-offset: -2px;
  }
</style>
