<script lang="ts">
  import { onMount, tick } from 'svelte';
  import { Button, Card, Snackbar } from 'm3-svelte';
  import Sidebar from './components/Sidebar.svelte';
  import Review from './components/Review.svelte';
  import Browse from './components/Browse.svelte';
  import Templates from './components/Templates.svelte';
  import Activity from './components/Activity.svelte';
  import Icon from './components/Icon.svelte';
  import { readStored, writeStored } from './lib/api';
  const version = import.meta.env.VITE_ZIKRON_VERSION ?? 'development';
  const tabs: Record<string, { title: string; icon: string; description?: string }> = {
    browse: { title: 'Browse', icon: 'database_search', description: 'Your card browser will live here.' },
    'templates': { title: 'Templates', icon: 'list_alt' },
    settings: { title: 'Settings', icon: 'settings', description: 'Your app and scheduling preferences will live here.' },
    help: { title: 'Help', icon: 'help' }
  };
  let active = $state('review');
  let reviewEditId = $state<string>();
  let ready = $state(false);
  let navigationHeight = $state(0);
  let theme = $state<'dark' | 'light'>('dark');
  function route() {
    if (location.hash === '#main-content') return;
    const value = location.hash.replace(/^#\/?/, '').split('/')[0];
    active = value === 'activity' || value === 'stats' ? 'activity' : Object.hasOwn(tabs, value) ? value : 'review';
    document.title = 'Zikron · ' + (active === 'activity' ? 'Activity' : tabs[active]?.title ?? 'Review');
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
  onMount(() => {
    const saved = readStored<string>(localStorage, 'zikron.theme', 'dark');
    theme = saved === 'light' ? 'light' : 'dark';
    route();
    ready = true;
  });
  $effect(() => {
    document.documentElement.dataset.theme = theme;
    if (ready) writeStored(localStorage, 'zikron.theme', theme);
  });
</script>

<svelte:window onhashchange={route} />
<a class="skip-link" href="#main-content">Skip to content</a>
<div class="app-shell" style:--measured-navigation-height={navigationHeight ? navigationHeight + "px" : null}>
  <Sidebar {active} {theme} bind:height={navigationHeight} toggleTheme={() => { theme = theme === 'dark' ? 'light' : 'dark'; }} />
  <div class="workspace" class:has-side-panel={(active === 'browse' && !reviewEditId) || active === 'templates'}>
    <main class:browse-active={active === 'browse'} id="main-content" tabindex="-1">
      <!-- Keep Review mounted: tab navigation must not discard the current session. -->
      <div class="review-route" hidden={active !== 'review'}><Review active={active === 'review'} onEditCard={editReviewCard} /></div>
      <div hidden={active !== 'browse' || !!reviewEditId}><Browse active={active === 'browse' && !reviewEditId} /></div>
      {#if reviewEditId}
        <div hidden={active !== 'browse'}>
          <Browse active={active === 'browse'} {reviewEditId} onReviewEditDone={returnToReview} />
        </div>
      {/if}
      <div hidden={active !== 'templates'}><Templates active={active === 'templates'}/></div>
      {#if active === 'activity'}
        <Activity />
      {:else if active === 'help'}
        <h1 class="sr-only">Help</h1>
        <section class="about-panel" aria-labelledby="about-zikron">
          <Card variant="outlined">
            <h2 id="about-zikron">About Zikron</h2>
            <p class="muted">Version {version}</p>
          </Card>
        </section>
      {:else if active === 'settings'}
        <h1 class="sr-only">{tabs[active].title}</h1>
        <section class="placeholder-panel">
          <Card variant="outlined">
          <Icon name={tabs[active].icon} size={40} />
          <h2>{tabs[active].title} is coming later</h2>
          <p>{tabs[active].description}</p>
          <p>Your place in Review is kept while you’re here.</p>
          <div class="placeholder-actions"><Button variant="text" href="#/review" iconType="left">Back to Review <Icon name="chevron_right" size={20} /></Button></div>
          </Card>
        </section>
      {/if}
    </main>
  </div>
  <div class="notification-host" role="status" aria-live="polite" aria-atomic="true"><Snackbar /></div>
</div>
