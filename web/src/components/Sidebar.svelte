<script lang="ts">
  import Icon from './Icon.svelte';
  let { active, theme, toggleTheme }: {
    active: string; theme: 'dark' | 'light'; toggleTheme: () => void
  } = $props();
  const tabs = [
    { id: 'review', label: 'Review', icon: 'cards_stack' },
    { id: 'browse', label: 'Browse', icon: 'database_search' },
    { id: 'activity', label: 'Activity', icon: 'history' },
    { id: 'sync', label: 'Sync', icon: 'sync' },
    { id: 'settings', label: 'Settings', icon: 'settings' },
    { id: 'help', label: 'Help', icon: 'help' }
  ];
</script>

<aside class="sidebar">
  <nav aria-label="Main navigation">
    {#each tabs as tab}
      <a href="#/{tab.id}" draggable="false" class:active={active === tab.id}
         aria-current={active === tab.id ? 'page' : undefined}>
        <span class="nav-icon"><Icon name={tab.icon} size={26} /></span>
        <span>{tab.label}</span>
      </a>
    {/each}
  </nav>
  <button class="theme-toggle icon-button" onclick={toggleTheme}
          aria-label={theme === 'dark' ? 'Switch to light mode' : 'Switch to dark mode'}
          title={theme === 'dark' ? 'Switch to light mode' : 'Switch to dark mode'}>
    <Icon name={theme === 'dark' ? 'light_mode' : 'dark_mode'} size={28} />
  </button>
</aside>
