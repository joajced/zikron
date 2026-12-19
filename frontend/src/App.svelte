<script lang="ts">
  import { onMount, tick } from 'svelte';
  import { Snackbar } from 'm3-svelte';
  import Sidebar from './components/Sidebar.svelte';
  import Review from './components/Review.svelte';
  import Browse from './components/Browse.svelte';
  import Templates from './components/Templates.svelte';
  import Activity from './components/Activity.svelte';
  import Dropdown from './components/Dropdown.svelte';
  const version = import.meta.env.VITE_ZIKRON_VERSION ?? 'development';
  const nativePopovers = CSS.supports('selector(:popover-open)');
  const tabs: Record<string, string> = {
    browse: 'Browse',
    templates: 'Templates',
    settings: 'Settings'
  };
  const themePreferenceKey = 'zikron.themePreference';
  const themeOptions = [
    { value: 'system', text: 'Follow system' },
    { value: 'light', text: 'Light' },
    { value: 'dark', text: 'Dark' }
  ];
  function themeChoice(value: string | undefined) {
    return value === 'light' || value === 'dark' ? value : 'system';
  }
  let active = $state('review');
  let reviewEditId = $state<string>();
  let navigationHeight = $state(0);
  let theme = $state(themeChoice(document.documentElement.dataset.theme));

  function setTheme(value: string) {
    theme = themeChoice(value);
    if (theme === 'system') delete document.documentElement.dataset.theme;
    else document.documentElement.dataset.theme = theme;

    try {
      localStorage.setItem(themePreferenceKey, theme);
    } catch {
      // The choice still applies while this page is open.
    }
  }

  // A tap on blank space in older WebKit may never move focus or send a click.
  function dismissOutsidePopover(event: TouchEvent) {
    const target = event.target;
    if (!(target instanceof Element)) return;
    const menu = document.querySelector<HTMLElement>('[popover="auto"]:popover-open');
    if (!menu || menu.contains(target)) return;
    const trigger = target.closest('[popovertarget]');
    if (trigger?.getAttribute('popovertarget') !== menu.id) menu.hidePopover();
  }

  function route() {
    if (location.hash === '#main-content') return;
    const value = location.hash.replace(/^#\/?/, '').split('/')[0];
    active =
      value === 'activity' || value === 'stats'
        ? 'activity'
        : Object.hasOwn(tabs, value)
          ? value
          : 'review';
    document.title =
      'Zikron · ' + (active === 'activity' ? 'Activity' : (tabs[active] ?? 'Review'));
  }

  async function editReviewCard(id: string) {
    reviewEditId ??= id;
    location.hash = '#/browse';
    route();
    await tick();
    document.getElementById('cancel-review-edit')?.focus();
  }

  async function returnToReview() {
    reviewEditId = undefined;
    location.hash = '#/review';
    route();
    await tick();
    document.getElementById('study-options-trigger')?.focus();
  }
  onMount(route);
</script>

<svelte:window
  onhashchange={route}
  ontouchstart={nativePopovers ? undefined : dismissOutsidePopover}
/>
<a class="skip-link" href="#main-content">Skip to content</a>
<div
  class="app-shell"
  style:--measured-navigation-height={navigationHeight ? navigationHeight + 'px' : null}
>
  <Sidebar {active} bind:height={navigationHeight} />
  <div
    class="workspace"
    class:mobile-surface={active === 'settings' || active === 'activity'}
    class:has-side-panel={(active === 'browse' && !reviewEditId) || active === 'templates'}
  >
    <main class:browse-active={active === 'browse'} id="main-content" tabindex="-1">
      <!-- Keep Review mounted: tab navigation must not discard the current session. -->
      <div class="review-route" hidden={active !== 'review'}>
        <Review active={active === 'review'} onEditCard={editReviewCard} />
      </div>
      <div hidden={active !== 'browse' || !!reviewEditId}>
        <Browse active={active === 'browse' && !reviewEditId} />
      </div>
      {#if reviewEditId}
        <div hidden={active !== 'browse'}>
          <Browse active={active === 'browse'} {reviewEditId} onReviewEditDone={returnToReview} />
        </div>
      {/if}
      <div hidden={active !== 'templates'}><Templates active={active === 'templates'} /></div>
      {#if active === 'activity'}
        <Activity />
      {:else if active === 'settings'}
        <h1 class="sr-only">Settings</h1>
        <div class="settings">
          <section aria-labelledby="appearance-heading">
            <h2 id="appearance-heading">Appearance</h2>
            <Dropdown
              label="Theme"
              options={themeOptions}
              value={theme}
              inlineLabel
              onchange={setTheme}
            />
          </section>
          <section aria-labelledby="about-zikron">
            <h2 id="about-zikron">About Zikron</h2>
            <p class="muted">Version {version}</p>
          </section>
        </div>
      {/if}
    </main>
  </div>
  <div class="notification-host" role="status" aria-live="polite" aria-atomic="true">
    <Snackbar />
  </div>
</div>
