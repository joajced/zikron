<script lang="ts">
  import { onMount } from 'svelte';
  import Sidebar from './components/Sidebar.svelte';
  import Review from './components/Review.svelte';
  import Browse from './components/Browse.svelte';
  import Activity from './components/Activity.svelte';
  import Icon from './components/Icon.svelte';
  import { readStored, writeStored } from './lib/api';
  const tabs: Record<string, { title: string; icon: string; description: string }> = {
    browse: { title: 'Browse', icon: 'database_search', description: 'Your card browser will live here.' },
    sync: { title: 'Sync', icon: 'sync', description: 'Synchronization will be available here.' },
    settings: { title: 'Settings', icon: 'settings', description: 'Your app and scheduling preferences will live here.' },
    help: { title: 'Help', icon: 'help', description: 'Guides and help will live here.' }
  };
  let active = $state('review');
  let ready = $state(false);
  let theme = $state<'dark' | 'light'>('dark');
  function route() {
    if (location.hash === '#main-content') return;
    const value = location.hash.replace(/^#\/?/, '').split('/')[0];
    active = value === 'activity' || value === 'stats' ? 'activity' : Object.hasOwn(tabs, value) ? value : 'review';
    document.title = 'Zikron · ' + (active === 'activity' ? 'Activity' : tabs[active]?.title ?? 'Review');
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
<Sidebar {active} {theme} toggleTheme={() => { theme = theme === 'dark' ? 'light' : 'dark'; }} />
<div class="workspace">
  <main class:browse-active={active === 'browse'} id="main-content" tabindex="-1">
    <!-- Keep Review mounted: tab navigation must not discard the current session. -->
    <div class="review-route" hidden={active !== 'review'}><Review active={active === 'review'} /></div>
    <div hidden={active !== 'browse'}><Browse active={active === 'browse'} /></div>
    {#if active === 'activity'}
      <Activity />
    {:else if active !== 'browse' && tabs[active]}
      <div class="page-header"><h1>{tabs[active].title}</h1></div>
      <section class="placeholder-panel">
        <Icon name={tabs[active].icon} size={40} />
        <h2>{tabs[active].title} is coming later</h2>
        <p>{tabs[active].description}</p>
        <p>Your place in Review is kept while you’re here.</p>
        <a class="text-button" href="#/review">BACK TO REVIEW <Icon name="chevron_right" size={20} /></a>
      </section>
    {/if}
  </main>
</div>
