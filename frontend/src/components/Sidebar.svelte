<script lang="ts">
  import { Button } from 'm3-svelte';
  import Icon from './Icon.svelte';

  let { active, theme, toggleTheme, height = $bindable(0) }: {
    active: string; theme: 'dark' | 'light'; toggleTheme: () => void; height?: number;
  } = $props();

  const tabs = [
    { id: 'review', label: 'Review', icon: 'cards_stack' },
    { id: 'browse', label: 'Browse', icon: 'database_search' },
    { id: 'templates', label: 'Templates', icon: 'list_alt' },
    { id: 'activity', label: 'Activity', icon: 'history' },
    { id: 'settings', label: 'Settings', icon: 'settings' },
    { id: 'help', label: 'Help', icon: 'help' }
  ];

  function navigateByKey(event: KeyboardEvent & {currentTarget: HTMLAnchorElement}, index: number) {
    if (event.altKey || event.ctrlKey || event.metaKey || event.shiftKey) return;
    if (event.key === ' ') {
      event.preventDefault();
      if (!event.repeat) event.currentTarget.click();
      return;
    }

    let target: number;
    switch (event.key) {
      case 'ArrowDown':
      case 'ArrowRight':
        target = (index + 1) % tabs.length;
        break;
      case 'ArrowUp':
      case 'ArrowLeft':
        target = (index + tabs.length - 1) % tabs.length;
        break;
      case 'Home':
        target = 0;
        break;
      case 'End':
        target = tabs.length - 1;
        break;
      default:
        return;
    }

    event.preventDefault();
    event.currentTarget.parentElement?.querySelectorAll('a')[target]?.focus();
  }
</script>

<div class="app-navigation" bind:offsetHeight={height}>
  <nav class="navigation-destinations" aria-label="Main navigation" style:--navigation-count={tabs.length}>
    {#each tabs as tab, index (tab.id)}
      {@const selected = active === tab.id}
      <a class="navigation-destination" href="#/{tab.id}" draggable={false}
        aria-current={selected ? 'page' : undefined} onkeydown={event => navigateByKey(event, index)}>
        <span class="navigation-icon m3-layer" class:strong-icon={selected && tab.icon === 'history'}>
          <Icon name={tab.icon} filled={selected} />
        </span>
        <span class="navigation-label">{tab.label}</span>
      </a>
    {/each}
  </nav>

  <div class="theme-toggle">
    <Button variant="text" iconType="full" aria-label={theme === 'dark' ? 'Switch to light mode' : 'Switch to dark mode'}
      title={theme === 'dark' ? 'Switch to light mode' : 'Switch to dark mode'} onclick={toggleTheme}>
      <Icon name={theme === 'dark' ? 'light_mode' : 'dark_mode'} />
    </Button>
  </div>
</div>

<style>
  .app-navigation {
    position: fixed;
    inset: 0 auto 0 0;
    z-index: 20;
    display: flex;
    flex-direction: column;
    inline-size: var(--sidebar-width);
    padding-block-start: 24px;
    background: var(--m3c-surface-container);
    border-inline-end: 1px solid var(--m3c-outline-variant);
    transition: background-color var(--m3-easing), border-color var(--m3-easing);
  }

  .navigation-destinations {
    display: flex;
    flex-direction: column;
    gap: 12px;
    min-block-size: 0;
    overflow-y: auto;
  }

  .navigation-destination {
    display: flex;
    flex-direction: column;
    align-items: center;
    justify-content: center;
    flex: none;
    gap: 4px;
    min-block-size: 56px;
    padding: 2px 6px;
    text-align: center;
    color: var(--m3c-on-surface-variant);
  }

  .navigation-destination:focus-visible {
    outline-offset: -3px;
  }

  .navigation-icon {
    position: relative;
    isolation: isolate;
    overflow: hidden;
    display: grid;
    place-items: center;
    inline-size: min(56px, 100%);
    block-size: 32px;
    flex: none;
    border-radius: var(--m3-shape-full, 999px);
  }

  .navigation-icon::before, .navigation-icon::after {
    content: '';
    position: absolute;
    inset: 0;
    border-radius: inherit;
    pointer-events: none;
  }

  .navigation-icon::before {
    z-index: -1;
    background: var(--m3c-primary-container);
    opacity: 0;
    transform: scaleX(0.35);
    transition: transform var(--m3-easing-spatial), opacity var(--m3-easing-fast);
  }

  .navigation-icon::after {
    background: currentColor;
    opacity: 0;
    transition: opacity var(--m3-easing-fast);
  }

  @media (hover: hover) {
    .navigation-destination:hover .navigation-icon::after { opacity: 0.08; }
  }

  .navigation-destination:active .navigation-icon::after,
  .navigation-destination:focus-visible .navigation-icon::after { opacity: 0.12; }

  .navigation-label {
    max-inline-size: 100%;
    overflow-wrap: anywhere;
    font-size: .75rem;
    line-height: 1.35;
    font-weight: 500;
  }

  .navigation-destination[aria-current="page"] .navigation-icon { color: var(--m3c-on-primary-container); }
  .navigation-destination[aria-current="page"] .navigation-icon::before { opacity: 1; transform: scaleX(1); }
  .navigation-destination[aria-current="page"] .navigation-label { color: var(--m3c-primary); font-weight: 600; }
  .strong-icon :global(svg path) { stroke: currentColor; stroke-width: .8; stroke-linejoin: round; }

  .theme-toggle {
    display: flex;
    justify-content: center;
    flex: none;
    margin-block-start: auto;
    padding-block: 8px max(16px, env(safe-area-inset-bottom, 0px));
  }

  @media (max-height: 600px) {
    .app-navigation { padding-block-start: 4px; }
  }

  @media (max-width: 600px) {
    .app-navigation {
      inset: auto 0 0;
      inline-size: auto;
      flex-direction: row;
      align-items: center;
      padding-block: 0 env(safe-area-inset-bottom, 0px);
      padding-inline: env(safe-area-inset-left, 0px) env(safe-area-inset-right, 0px);
      border-inline-end: 0;
      border-block-start: 1px solid var(--m3c-outline-variant);
    }

    .navigation-destinations {
      flex: 1;
      min-inline-size: 0;
      flex-direction: row;
      gap: 0;
      overflow: visible;
    }

    .navigation-destination {
      flex: 1 1 auto;
      min-inline-size: min(48px, calc(100% / var(--navigation-count)));
      min-block-size: 64px;
      padding: 6px 0;
    }

    .theme-toggle { margin: 0; padding: 0 2px; }
  }
</style>
