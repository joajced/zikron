<script lang="ts">
  import { Button, NavCMLX, NavCMLXItem, NavigationRail, NavigationRailItem } from 'm3-svelte';
  import { materialIcon } from '../lib/materialIcons';
  import Icon from './Icon.svelte';
  let { active, theme, toggleTheme }: {
    active: string; theme: 'dark' | 'light'; toggleTheme: () => void
  } = $props();
  const tabs = [
    { id: 'review', label: 'Review', icon: 'cards_stack' },
    { id: 'browse', label: 'Browse', icon: 'database_search' },
    { id: 'templates', label: 'Templates', icon: 'list_alt' },
    { id: 'activity', label: 'Activity', icon: 'history' },
    { id: 'settings', label: 'Settings', icon: 'settings' },
    { id: 'help', label: 'Help', icon: 'help' }
  ];
</script>

{#snippet themeButton()}
  <Button variant="text" iconType="full" aria-label={theme === 'dark' ? 'Switch to light mode' : 'Switch to dark mode'}
    title={theme === 'dark' ? 'Switch to light mode' : 'Switch to dark mode'} onclick={toggleTheme}>
    <Icon name={theme === 'dark' ? 'light_mode' : 'dark_mode'} />
  </Button>
{/snippet}

<aside class="sidebar" aria-label="Main navigation">
  <NavigationRail collapse="no">
    {#each tabs as tab}
      <NavigationRailItem href="#/{tab.id}" draggable={false} label={tab.label} aria-label={tab.label} icon={materialIcon(tab.icon)}
        active={active === tab.id} aria-current={active === tab.id ? 'page' : undefined} />
    {/each}
  </NavigationRail>
  <div class="theme-toggle">{@render themeButton()}</div>
</aside>
<header class="mobile-nav" aria-label="Main navigation">
  <NavCMLX variant="compact">
    {#each tabs as tab}
      <NavCMLXItem variant="compact" href="#/{tab.id}" draggable={false} text={tab.label} aria-label={tab.label}
        icon={materialIcon(tab.icon)} selected={active === tab.id}
        aria-current={active === tab.id ? 'page' : undefined} />
    {/each}
  </NavCMLX>
  <div class="mobile-theme">{@render themeButton()}</div>
</header>
