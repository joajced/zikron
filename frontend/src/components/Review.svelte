<script lang="ts">
  import { onMount, tick } from 'svelte';
  import { Button, Dialog, Divider, Menu, MenuItem, TextFieldOutlined, snackbar } from 'm3-svelte';
  import { materialIcon } from '../lib/materialIcons';
  import { sanitize } from '../lib/cardContent';
  import Icon from './Icon.svelte';
  import Emoji from './Emoji.svelte';
  import { request, readStored, writeStored, type Deck, type Card, type CardType } from '../lib/api';

  let { active = true }: { active?: boolean } = $props();
  type Session = { deck: Deck; cards: Card[]; index: number; revealed: boolean };
  type SavedSession = { deckId: string; cardId?: string; index: number; revealed: boolean; view: string };
  let decks = $state<Deck[]>([]);
  let icons = $state<Record<string, string>>({});
  let types = $state<Record<string, CardType>>({});
  let loading = $state(true);
  let loadFailed = $state(false);
  let view = $state<'decks' | 'study'>('decks');
  let session = $state<Session | null>(null);
  let pendingStudy = $state<string | null>(null);
  let openMenu = $state<string | null>(null);
  let menuAbove = $state(false);
  let studyMenuOpen = $state(false);
  let ready = $state(false);
  let modal = $state<'deck' | 'edit' | 'delete' | 'end' | null>(null);
  let selectedDeck = $state<Deck | null>(null);
  let name = $state('');
  let emoji = $state('');
  let formError = $state('');
  let saving = $state(false);
  let dialogOpen = $state(false);
  const dialogTitle = $derived(modal === 'deck' ? 'Create deck' : modal === 'delete' ? 'Delete deck' : modal === 'end' ? 'End session?' : 'Edit deck');
  const emojis = ['🇩🇪', '🇹🇷', '🇮🇱', '🇬🇧', '🇫🇷', '🇪🇸', '🇯🇵', '🇰🇷', '📚', '🧠', '🧬', '💻', '🎵', '🌍', '✏️', '📐'];
  // Presentation data until scheduling and review history are available.
  const previewCounts = [[5, 0, 37], [10, 4, 82], [0, 22, 122]];
  const countLabels = ['New', 'Learn', 'Due'];
  const previewRatings = [
    { key: '1', label: 'Again', interval: '< 1 min' },
    { key: '2', label: 'Hard', interval: '6 min' },
    { key: '3', label: 'Good', interval: '1 day' },
    { key: '4', label: 'Easy', interval: '4 days' }
  ];
  const card = $derived(session?.cards[session.index] ?? null);
  const entries = $derived.by(() => {
    if (!card) return [];
    const definitions = types[card.cardTypeId]?.fieldDefinitions ?? [];
    return definitions.map(({ id, name }) => ({ id, name, html: card.fields[id] ?? '' }));
  });

  function message(error: unknown) { return error instanceof Error ? error.message : 'Something went wrong.'; }

  async function loadDecks() {
    loading = true; loadFailed = false;
    try { decks = await request<Deck[]>('/api/decks'); }
    catch (error) {
      loadFailed = true;
      if (active) snackbar(message(error), { Retry: () => void loadDecks() }, true, 8000);
    }
    finally { loading = false; }
  }

  async function startSession(deck: Deck, saved?: SavedSession) {
    openMenu = null; studyMenuOpen = false;
    if (session?.deck.id === deck.id && !saved) { view = 'study'; return; }
    pendingStudy = deck.id;
    try {
      const cards = await request<Card[]>('/api/decks/' + deck.id + '/cards');
      await Promise.all([...new Set(cards.map(card => card.cardTypeId))].map(async id => {
        if (!types[id]) types[id] = await request<CardType>('/api/card-types/' + id);
      }));
      if (!decks.some(item => item.id === deck.id)) return;
      let index = saved?.cardId ? cards.findIndex(card => card.id === saved.cardId) : saved?.index ?? 0;
      if (!Number.isInteger(index) || index < 0 || index > cards.length) index = 0;
      session = { deck, cards, index, revealed: saved?.revealed === true };
      view = saved?.view === 'decks' ? 'decks' : 'study';
    } catch (error) { if (active) snackbar(message(error), { Retry: () => void startSession(deck, saved) }, true, 8000); }
    finally { pendingStudy = null; }
  }
  function rateAnswer(key: string) {
    if (!session?.revealed || !card || !previewRatings.some(rating => rating.key === key)) return;
    studyMenuOpen = false;
    session.index += 1; session.revealed = false;
  }
  function revealAnswer() { if (session && card) session.revealed = true; }
  async function toggleStudyMenu() {
    studyMenuOpen = !studyMenuOpen;
    if (studyMenuOpen) {
      await tick();
      document.getElementById('study-options-menu')?.focus();
    }
  }

  async function openDialog(kind: 'deck' | 'edit' | 'delete' | 'end', deck: Deck | null = null) {
    openMenu = null; studyMenuOpen = false; selectedDeck = deck;
    name = kind === 'edit' ? deck?.name ?? '' : '';
    emoji = deck ? icons[deck.id] ?? '' : '';
    formError = ''; modal = kind;
    dialogOpen = true;
    await tick();
    if (kind === 'delete' || kind === 'end') document.getElementById('cancel-review-dialog')?.focus();
    else document.querySelector<HTMLInputElement>('#review-dialog input')?.focus();
  }
  function closeDialog() { if (!saving) dialogOpen = false; }

  async function submit() {
    if (saving) return;
    if (modal === 'end') {
      session = null; view = 'decks'; studyMenuOpen = false; dialogOpen = false;
      return;
    }
    saving = true; formError = '';
    try {
      if (modal === 'deck') {
        if (!name.trim()) throw new Error('Enter a deck name.');
        const deck = await request<Deck>('/api/decks', { name: name.trim() });
        decks = [...decks, deck]; icons[deck.id] = emoji.trim();
        snackbar('Deck created.', undefined, true);
      } else if (modal === 'edit' && selectedDeck) {
        const updatedName = name.trim();
        if (!updatedName) throw new Error('Enter a deck name.');
        if (updatedName !== selectedDeck.name) {
          const deck = await request<Deck>('/api/decks/' + selectedDeck.id, { name: updatedName }, 'PATCH');
          decks = decks.map(item => item.id === deck.id ? deck : item);
          if (session?.deck.id === deck.id) session.deck = deck;
        }
        icons[selectedDeck.id] = emoji.trim();
        snackbar('Deck updated.', undefined, true);
      } else if (modal === 'delete' && selectedDeck) {
        const id = selectedDeck.id;
        await request<void>('/api/decks/' + id, undefined, 'DELETE');
        decks = decks.filter(deck => deck.id !== id);
        delete icons[id];
        if (session?.deck.id === id) {
          session = null;
          view = 'decks';
        }
        window.dispatchEvent(new CustomEvent('zikron-deck-deleted', { detail: id }));
        snackbar('Deck deleted.', undefined, true);
      }
      writeStored(localStorage, 'zikron.deck-icons', icons);
      saving = false; dialogOpen = false;
    } catch (error) { formError = message(error); }
    finally { saving = false; }
  }
  function outsideMenu(event: PointerEvent) {
    const target = event.target instanceof Element ? event.target : null;
    if (!target?.closest('.deck-menu')) openMenu = null;
    if (!target?.closest('.study-more')) studyMenuOpen = false;
  }
  function keydown(event: KeyboardEvent) {
    if (openMenu && event.target instanceof Element && event.target.closest('.deck-menu .context-menu')) menuKey(event);
    if (event.key === 'Escape' && openMenu) {
      document.getElementById('deck-options-' + openMenu)?.focus(); openMenu = null;
    }
    if (event.key === 'Escape' && studyMenuOpen) {
      studyMenuOpen = false;
      document.getElementById('study-options-trigger')?.focus();
      event.preventDefault();
      return;
    }
    const target = event.target instanceof Element ? event.target : null;
    if (!active || view !== 'study' || !session || !card || modal || openMenu || studyMenuOpen
        || event.defaultPrevented || event.repeat || event.ctrlKey || event.altKey || event.metaKey
        || target?.closest('input, textarea, select, a, [contenteditable]')) return;
    if (session.revealed && previewRatings.some(rating => rating.key === event.key)) {
      event.preventDefault();
      rateAnswer(event.key);
    } else if (event.code === 'Space' && (!target?.closest('button') || target.closest('.study-rating-controls'))) {
      event.preventDefault();
      if (session.revealed) rateAnswer('3'); else revealAnswer();
    }
  }
  async function toggleMenu(id: string) {
    menuAbove = false;
    openMenu = openMenu === id ? null : id;
    if (openMenu) {
      await tick();
      const menu = document.getElementById('deck-menu-' + id);
      const trigger = document.getElementById('deck-options-' + id);
      if (menu && trigger) {
        const height = menu.getBoundingClientRect().height;
        const button = trigger.getBoundingClientRect();
        menuAbove = window.innerHeight - button.bottom < height + 8 && button.top > height + 8;
        await tick();
        menu.querySelector<HTMLButtonElement>('button:not(:disabled)')?.focus();
      }
    }
  }
  function menuKey(event: KeyboardEvent) {
    if (!['ArrowDown', 'ArrowUp', 'Home', 'End'].includes(event.key)) return;
    event.preventDefault();
    const menu = document.getElementById('deck-menu-' + openMenu);
    if (!menu) return;
    const buttons = [...menu.querySelectorAll<HTMLButtonElement>('button:not(:disabled)')];
    const index = buttons.indexOf(document.activeElement as HTMLButtonElement);
    const next = event.key === 'Home' ? 0 : event.key === 'End' ? buttons.length - 1
      : (index + (event.key === 'ArrowDown' ? 1 : -1) + buttons.length) % buttons.length;
    buttons[next]?.focus();
  }

  $effect(() => {
    if (!active) { openMenu = null; studyMenuOpen = false; }
  });

  onMount(() => {
    const deleted = (event: Event) => {
      if (!session) return;
      const id = (event as CustomEvent<string>).detail;
      const index = session.cards.findIndex(card => card.id === id);
      if (index < 0) return;
      session.cards = session.cards.filter(card => card.id !== id);
      if (index < session.index) session.index--;
      else if (index === session.index) session.revealed = false;
    };
    const updated = (event: Event) => {
      if (!session) return;
      const changed = (event as CustomEvent<Card>).detail;
      session.cards = session.cards.map(card => card.id === changed.id ? changed : card);
    };
    const added = (event: Event) => {
      const changed = (event as CustomEvent<Card>).detail;
      if (session?.deck.id === changed.deckId && !session.cards.some(card => card.id === changed.id)) {
        session.cards = [...session.cards, changed];
      }
    };
    window.addEventListener('zikron-card-added', added);
    window.addEventListener('zikron-card-deleted', deleted);
    window.addEventListener('zikron-card-updated', updated);
    icons = readStored(localStorage, 'zikron.deck-icons', {});
    const saved = readStored<SavedSession | null>(sessionStorage, 'zikron.review-session', null);
    ready = true;
    void loadDecks().then(() => {
      if (saved && typeof saved.deckId === 'string') {
        const deck = decks.find(deck => deck.id === saved.deckId);
        if (deck) void startSession(deck, saved);
      }
    });
    return () => {
      window.removeEventListener('zikron-card-added', added);
      window.removeEventListener('zikron-card-deleted', deleted);
      window.removeEventListener('zikron-card-updated', updated);
    };
  });
  $effect(() => {
    if (ready) writeStored(sessionStorage, 'zikron.review-session', session ? {
      deckId: session.deck.id, cardId: card?.id, index: session.index,
      revealed: session.revealed, view
    } : null);
  });
</script>

<svelte:window onpointerdown={outsideMenu} onkeydown={keydown} />
{#if view === 'decks'}
  <div class="page-header">
    <h1>Review</h1>
    <div class="page-actions overview-actions">
      <Button variant="outlined" iconType="left" disabled title="File import is not available yet"><Icon name="download" size={20} /> Import file</Button>
      <Button iconType="left" onclick={() => openDialog('deck')}><Icon name="add" size={20} /> Create deck</Button>
    </div>
  </div>
  <section class="deck-panel" aria-label="Decks">
    <div class="deck-table" role="table" aria-label="Your decks" aria-describedby="preview-counts">
      <div role="rowgroup">
        <div class="deck-grid deck-table-head" role="row">
          <span role="columnheader" class="deck-column-heading">Deck</span>
          {#each countLabels as label}<span role="columnheader">{label}</span>{/each}
          <span role="columnheader" class="blank-heading"><span class="sr-only">Study</span></span>
          <span role="columnheader" class="blank-heading"><span class="sr-only">Custom study</span></span>
          <span role="columnheader" class="blank-heading"><span class="sr-only">Options</span></span>
        </div>
      </div>
      <div class="deck-table-body" role="rowgroup">
        {#if loading}<p class="empty-state" role="status">Loading decks…</p>
        {:else if loadFailed && !decks.length}
          <div class="empty-state"><p>Could not load decks.</p><Button variant="text" iconType="left" onclick={loadDecks}><Icon name="refresh" size={20} /> Try again</Button></div>
        {:else if !decks.length}
          <div class="empty-state"><h2>Your first deck starts here.</h2><p>Create a deck to start collecting what you want to remember.</p><Button variant="text" onclick={() => openDialog('deck')}>Create deck</Button></div>
        {:else}
          {#each decks as deck, index (deck.id)}
            <div class="deck-grid deck-row" role="row">
              <div class="deck-name" role="cell">
                <span class="deck-icon">
                  {#if icons[deck.id]}<Emoji value={icons[deck.id]} />{:else}<Icon name="cards_stack" />{/if}
                </span>
                <span class="deck-title" dir="auto">{deck.name}</span>
              </div>
              {#each previewCounts[index] ?? [0, 0, 0] as count, column}
                <span role="cell" class="deck-count" class:zero={count === 0} data-label={countLabels[column]}>{count || '-'}</span>
              {/each}
              <div role="cell" class="study-action">
                <Button variant="tonal" disabled={pendingStudy !== null} onclick={() => startSession(deck)}>
                  {pendingStudy === deck.id ? 'Loading…' : 'Study now'}
                </Button>
              </div>
              <span role="cell" class="custom-action"><Button variant="text" disabled title="Custom study is not available yet">Custom study</Button></span>
              <div role="cell" class="deck-menu">
                <Button variant="text" iconType="full" id={'deck-options-' + deck.id} aria-label={deck.name + ' options'}
                  title={deck.name + ' options'} aria-expanded={openMenu === deck.id} onclick={() => toggleMenu(deck.id)}>
                  <Icon name="more_vert" />
                </Button>
                {#if openMenu === deck.id}
                  <div id={'deck-menu-' + deck.id} class="context-menu" class:opens-up={menuAbove} role="group" aria-label={deck.name + ' options'} tabindex="-1">
                    <Menu>
                      <MenuItem icon={materialIcon('edit')} onclick={() => openDialog('edit', deck)}>Edit deck</MenuItem>
                      <MenuItem icon={materialIcon('settings')} disabled onclick={() => {}}>Deck options</MenuItem>
                      <MenuItem icon={materialIcon('download')} disabled onclick={() => {}}>Export</MenuItem>
                      <Divider />
                      <div class="danger-menu-item"><MenuItem icon={materialIcon('delete')} onclick={() => openDialog('delete', deck)}>Delete</MenuItem></div>
                    </Menu>
                  </div>
                {/if}
              </div>
            </div>
          {/each}
        {/if}
      </div>
    </div>
    <p id="preview-counts" class="preview-note">New, Learn and Due counts are a design preview.</p>
  </section>
{:else if session}
  <section class="study-panel" aria-label={'Study ' + session.deck.name}>
    <header class="study-header">
      <h2 class="deck-name study-deck-name">
        <span class="study-deck-icon">
          {#if icons[session.deck.id]}<Emoji value={icons[session.deck.id]} />{:else}<Icon name="cards_stack" />{/if}
        </span>
        <bdi class="deck-title">{session.deck.name}</bdi>
      </h2>
      <div class="study-header-actions">
        {#if card}<p class="study-progress">Card {session.index + 1} of {session.cards.length}</p>{/if}
        <Button variant="outlined" onclick={() => openDialog('end')}>End session</Button>
      </div>
    </header>
    {#if !session.cards.length}
      <div class="study-empty"><Icon name="cards_stack" size={44} /><h2>No cards in this deck yet.</h2><p>Add cards in Browse to see them here.</p></div>
    {:else if !card}
      <div class="study-empty">
        <Icon name="check" size={44} /><h2>You’ve reached the end.</h2>
        <p>This was a preview. No scheduling or review history was changed.</p>
        <Button onclick={() => { if (session) { session.index = 0; session.revealed = false; } }}>Preview again</Button>
      </div>
    {:else}
      <div class="study-content">
        {#if !entries.length}<p class="muted">This card has no content yet.</p>{/if}
        {#each entries as field, index (field.id)}
          {#if index === 0 || session.revealed}
            <section class="card-field" class:answer={index > 0} aria-label={field.name}>
              <div class="card-html" dir="auto">{@html sanitize(field.html)}</div>
            </section>
          {/if}
        {/each}
      </div>
      <footer class="study-footer">
        <p class="muted study-notice">Scheduling is not available yet. Your place is kept when you switch tabs.</p>
        <div class="study-rating-controls">
          {#if !session.revealed}
            <Button size="m" onclick={revealAnswer} aria-keyshortcuts="Space">Show answer</Button>
          {:else}
            <div class="study-ratings" role="group" aria-label="Rate your answer (preview)">
              {#each previewRatings as rating (rating.label)}
                <div class="study-rating">
                  <span class="rating-interval">{rating.interval}</span>
                  <Button variant="tonal" style="width: 100%; min-width: 0; padding-inline: 8px;" aria-label={rating.label + ', ' + rating.interval} title={rating.label + ' (' + rating.key + (rating.key === '3' ? ' or Space' : '') + ')'} aria-keyshortcuts={rating.key + (rating.key === '3' ? ' Space' : '')} onclick={() => rateAnswer(rating.key)}>{rating.label}</Button>
                </div>
              {/each}
            </div>
          {/if}
        </div>
        <div class="study-more">
          <Button variant="text" iconType="left" id="study-options-trigger" aria-expanded={studyMenuOpen} title="More review options" onclick={toggleStudyMenu}><Icon name="more_vert" size={20} /> More</Button>
          {#if studyMenuOpen}
            <div id="study-options-menu" class="context-menu opens-up" role="group" aria-label="Review options" tabindex="-1">
              <Menu>
                <MenuItem icon={materialIcon('edit')} disabled onclick={() => {}}>Edit card</MenuItem>
                <MenuItem icon={materialIcon('archive')} disabled onclick={() => {}}>Bury card</MenuItem>
                <MenuItem icon={materialIcon('pause_circle')} disabled onclick={() => {}}>Suspend card</MenuItem>
                <Divider />
                <MenuItem icon={materialIcon('info')} disabled onclick={() => {}}>Card information</MenuItem>
              </Menu>
            </div>
          {/if}
        </div>
      </footer>
    {/if}
  </section>
{/if}

<Dialog id="review-dialog" headline={dialogTitle} aria-label={dialogTitle} bind:open={dialogOpen} closedby="closerequest"
  onclose={() => { modal = null; }} oncancel={(event) => { if (saving) event.preventDefault(); }}>
  <form id="review-form" class="form-stack" onsubmit={(event) => { event.preventDefault(); void submit(); }}>
    {#if modal === 'deck' || modal === 'edit'}
      <TextFieldOutlined label="Deck name" bind:value={name} required autocomplete="off" disabled={saving} />
    {/if}
    {#if modal === 'end'}
      <p>End the current review session? This only closes the local preview. No scheduling or review history will change.</p>
    {:else if modal === 'delete'}
      <p>Deleting <strong><bdi>{selectedDeck?.name}</bdi></strong> will permanently remove the deck and all of its cards.</p>
    {/if}
    {#if modal === 'deck' || modal === 'edit'}
      <div class="emoji-input">
        <TextFieldOutlined label="Emoji icon (optional)" bind:value={emoji} maxlength={16} autocomplete="off" disabled={saving} />
        <Button variant="text" onclick={() => { emoji = ''; }} disabled={saving}>Remove</Button>
      </div>
      <div class="emoji-picker" aria-label="Choose an emoji">
        {#each emojis as icon}
          <Button variant={emoji === icon ? 'tonal' : 'text'} iconType="full" aria-pressed={emoji === icon}
            aria-label={'Use ' + icon} onclick={() => { emoji = icon; }} disabled={saving}><Emoji value={icon} /></Button>
        {/each}
      </div>
    {/if}
    {#if formError}<p class="form-error" role="alert">{formError}</p>{/if}
  </form>
  {#snippet buttons()}
    <Button id="cancel-review-dialog" variant="text" type="button" disabled={saving} onclick={closeDialog}>Cancel</Button>
    {#if modal === 'end'}
      <Button type="submit" form="review-form">End session</Button>
    {:else if modal === 'delete'}
      <Button type="submit" form="review-form" style="--m3c-primary: var(--m3c-error); --m3c-on-primary: var(--m3c-on-error)" disabled={saving}>
        {saving ? 'Deleting…' : 'Delete deck'}
      </Button>
    {:else}
      <Button type="submit" form="review-form" disabled={saving}>
        {saving ? 'Saving…' : modal === 'deck' ? 'Create deck' : 'Save changes'}
      </Button>
    {/if}
  {/snippet}
</Dialog>
