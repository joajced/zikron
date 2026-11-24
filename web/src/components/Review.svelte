<script lang="ts">
  import { onMount, tick } from 'svelte';
  import { sanitize, createCard } from '../lib/cardContent';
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
  let loadError = $state('');
  let feedback = $state('');
  let view = $state<'decks' | 'study'>('decks');
  let session = $state<Session | null>(null);
  let pendingStudy = $state<string | null>(null);
  let openMenu = $state<string | null>(null);
  let menuAbove = $state(false);
  let profileMenu = $state(false);
  let ready = $state(false);
  let modal = $state<'deck' | 'card' | 'icon' | 'rename' | 'delete' | null>(null);
  let selectedDeck = $state<Deck | null>(null);
  let name = $state('');
  let emoji = $state('');
  let tags = $state('');
  let fieldValues = $state<Record<string, string>>({});
  let formError = $state('');
  let saving = $state(false);
  let loadingType = $state(false);
  let dialog: HTMLDialogElement;
  const emojis = ['🇩🇪', '🇹🇷', '🇮🇱', '🇬🇧', '🇫🇷', '🇪🇸', '🇯🇵', '🇰🇷', '📚', '🧠', '🧬', '💻', '🎵', '🌍', '✏️', '📐'];
  // Presentation data until scheduling and review history are available.
  const previewCounts = [[5, 0, 37], [10, 4, 82], [0, 22, 122]];
  const countLabels = ['New', 'Learn', 'Due'];
  const card = $derived(session?.cards[session.index] ?? null);
  const entries = $derived.by(() => {
    if (!card) return [];
    const definitions = types[card.cardTypeId]?.fieldDefinitions ?? [];
    return definitions.map(({ id, name }) => ({ id, name, html: card.fields[id] ?? '' }));
  });

  function message(error: unknown) { return error instanceof Error ? error.message : 'Something went wrong.'; }

  async function loadDecks() {
    loading = true; loadError = '';
    try { decks = await request<Deck[]>('/api/decks'); }
    catch (error) { loadError = message(error); }
    finally { loading = false; }
  }

  async function startSession(deck: Deck, saved?: SavedSession) {
    openMenu = null; profileMenu = false; feedback = '';
    if (session?.deck.id === deck.id && !saved) { view = 'study'; return; }
    pendingStudy = deck.id;
    try {
      const cards = await request<Card[]>('/api/decks/' + deck.id + '/cards');
      await Promise.all([...new Set(cards.map(card => card.cardTypeId))].map(async id => {
        if (!types[id]) types[id] = await request<CardType>('/api/card-types/' + id);
      }));
      let index = saved?.cardId ? cards.findIndex(card => card.id === saved.cardId) : saved?.index ?? 0;
      if (!Number.isInteger(index) || index < 0 || index > cards.length) index = 0;
      session = { deck, cards, index, revealed: saved?.revealed === true };
      view = saved?.view === 'decks' ? 'decks' : 'study';
    } catch (error) { feedback = message(error); }
    finally { pendingStudy = null; }
  }
  function advance() { if (session) { session.index += 1; session.revealed = false; } }

  async function openDialog(kind: 'deck' | 'card' | 'icon' | 'rename' | 'delete', deck: Deck | null = null) {
    openMenu = null; profileMenu = false; selectedDeck = deck;
    name = kind === 'rename' ? deck?.name ?? '' : '';
    emoji = deck ? icons[deck.id] ?? '' : '';
    tags = ''; fieldValues = {}; formError = ''; modal = kind;
    await tick();
    if (!dialog.open) dialog.showModal();
    if (kind === 'card') {
      loadingType = true;
      try {
        types['1'] = await request<CardType>('/api/card-types/1');
        fieldValues = Object.fromEntries(types['1'].fieldDefinitions.map(({ id }) => [id, '']));
      } catch (error) { formError = message(error); }
      finally { loadingType = false; }
    }
    await tick();
    dialog.querySelector<HTMLInputElement | HTMLTextAreaElement>('input, textarea')?.focus();
  }
  function closeDialog() { if (!saving) dialog.close(); }

  async function submit() {
    // Deletion remains a non-destructive preview until its data-removal policy is approved.
    if (saving || modal === 'delete') return;
    saving = true; formError = '';
    try {
      if (modal === 'deck') {
        if (!name.trim()) throw new Error('Enter a deck name.');
        const deck = await request<Deck>('/api/decks', { name: name.trim() });
        decks = [...decks, deck]; icons[deck.id] = emoji.trim(); feedback = 'Deck created.';
      } else if (modal === 'rename' && selectedDeck) {
        if (!name.trim()) throw new Error('Enter a deck name.');
        const deck = await request<Deck>('/api/decks/' + selectedDeck.id, { name: name.trim() }, 'PATCH');
        decks = decks.map(item => item.id === deck.id ? deck : item);
        if (session?.deck.id === deck.id) session.deck = deck;
        feedback = 'Deck renamed.';
      } else if (modal === 'icon' && selectedDeck) {
        icons[selectedDeck.id] = emoji.trim();
      } else if (modal === 'card' && selectedDeck) {
        if (!types['1'] || loadingType) throw new Error('The card type has not loaded. Please try again.');
        await createCard(selectedDeck.id, '1', fieldValues, tags.split(',').map(tag => tag.trim()).filter(Boolean));
        if (session?.deck.id === selectedDeck.id)
          session.cards = await request<Card[]>('/api/decks/' + selectedDeck.id + '/cards');
        feedback = 'Card added.';
      }
      writeStored(localStorage, 'zikron.deck-icons', icons);
      saving = false; dialog.close();
    } catch (error) { formError = message(error); }
    finally { saving = false; }
  }
  function outsideMenu(event: PointerEvent) {
    const target = event.target instanceof Element ? event.target : null;
    if (!target?.closest('.deck-menu')) openMenu = null;
    if (!target?.closest('.profile-control')) profileMenu = false;
  }
  function keydown(event: KeyboardEvent) {
    if (event.key === 'Escape' && profileMenu) {
      document.getElementById('current-profile')?.focus();
      profileMenu = false;
    }
    if (event.key === 'Escape' && openMenu) {
      document.getElementById('deck-options-' + openMenu)?.focus(); openMenu = null;
    }
    if (active && view === 'study' && card && !modal && !openMenu && event.code === 'Space'
        && !(event.target instanceof Element && event.target.closest('input, textarea, select, button, a, [contenteditable]'))) {
      event.preventDefault();
      if (session) { if (session.revealed) advance(); else session.revealed = true; }
    }
  }
  async function toggleMenu(id: string) {
    profileMenu = false;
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
  async function toggleProfile() {
    openMenu = null;
    profileMenu = !profileMenu;
    if (profileMenu) {
      await tick();
      document.getElementById('profile-menu')?.focus();
    }
  }
  function menuKey(event: KeyboardEvent) {
    if (!['ArrowDown', 'ArrowUp', 'Home', 'End'].includes(event.key)) return;
    event.preventDefault();
    const buttons = [...(event.currentTarget as HTMLElement).querySelectorAll<HTMLButtonElement>('button:not(:disabled)')];
    const index = buttons.indexOf(document.activeElement as HTMLButtonElement);
    const next = event.key === 'Home' ? 0 : event.key === 'End' ? buttons.length - 1
      : (index + (event.key === 'ArrowDown' ? 1 : -1) + buttons.length) % buttons.length;
    buttons[next]?.focus();
  }

  $effect(() => {
    if (!active) { openMenu = null; profileMenu = false; }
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
<div class="page-header" class:studying={view === 'study'}>
  <div class="heading-group">
    {#if view === 'study'}<button class="icon-button back-button" aria-label="Back to decks" onclick={() => { view = 'decks'; }}><Icon name="arrow_back" /></button>{/if}
    <h1>Review</h1>
  </div>
  {#if view === 'decks'}
    <div class="profile-control">
      <button id="current-profile" class="profile-trigger" aria-label="Profile: Joaquin" aria-haspopup="menu"
              aria-expanded={profileMenu} onclick={toggleProfile}>Joaquin <Icon name="expand_more" size={20} /></button>
      <p class="profile-meta">Last synced: 27/10/2025 at 21:43</p>
      {#if profileMenu}
        <div id="profile-menu" class="context-menu profile-menu" role="menu" aria-label="Profile options" tabindex="-1">
          <button role="menuitem" disabled title="Profiles are not implemented yet">Switch profile</button>
          <button role="menuitem" disabled title="Profiles are not implemented yet">Manage profiles</button>
        </div>
      {/if}
    </div>
  {/if}
</div>
{#if view === 'decks'}
  <div class="page-actions overview-actions">
    <button type="button" class="text-button" disabled title="File import is not available yet">IMPORT FILE</button>
    <button class="primary-button" onclick={() => openDialog('deck')}>CREATE DECK</button>
  </div>
{/if}
{#if feedback}<p class="page-feedback" role="status">{feedback}</p>{/if}
{#if view === 'decks'}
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
        {:else if loadError}
          <div class="empty-state" role="alert"><p>{loadError}</p><button class="text-button" onclick={loadDecks}><Icon name="refresh" size={18} /> TRY AGAIN</button></div>
        {:else if !decks.length}
          <div class="empty-state"><h2>Your first deck starts here.</h2><p>Create a deck to start collecting what you want to remember.</p><button class="text-button" onclick={() => openDialog('deck')}>CREATE DECK</button></div>
        {:else}
          {#each decks as deck, index (deck.id)}
            <div class="deck-grid deck-row" role="row">
              <div class="deck-name" role="cell">
                <button class="deck-emoji icon-button" aria-label={'Change icon for ' + deck.name} title="Change deck icon" onclick={() => openDialog('icon', deck)}>
                  {#if icons[deck.id]}<Emoji value={icons[deck.id]} />{:else}<Icon name="cards_stack" size={20} />{/if}
                </button>
                <span class="deck-title" dir="auto">{deck.name}</span>
              </div>
              {#each previewCounts[index] ?? [0, 0, 0] as count, column}
                <span role="cell" class="deck-count count-{column}" class:zero={count === 0} data-label={countLabels[column]}>{count || '-'}</span>
              {/each}
              <div role="cell" class="study-action"><button class="text-button" disabled={pendingStudy !== null} onclick={() => startSession(deck)}>
                {pendingStudy === deck.id ? 'LOADING…' : 'STUDY NOW'}
              </button></div>
              <span role="cell" class="custom-action"><button class="text-button" disabled title="Custom study is not available yet">CUSTOM STUDY</button></span>
              <div role="cell" class="deck-menu">
                <button id={'deck-options-' + deck.id} class="icon-button" aria-label={deck.name + ' options'}
                        aria-expanded={openMenu === deck.id} aria-haspopup="menu" onclick={() => toggleMenu(deck.id)}><Icon name="more_vert" /></button>
                {#if openMenu === deck.id}
                  <div id={'deck-menu-' + deck.id} class="context-menu" class:opens-up={menuAbove} role="menu" aria-label={deck.name + ' options'} tabindex="-1" onkeydown={menuKey}>
                    <button role="menuitem" onclick={() => openDialog('card', deck)}><Icon name="add" size={20} /> Add card</button>
                    <button role="menuitem" onclick={() => openDialog('rename', deck)}><Icon name="edit" size={20} /> Rename</button>
                    <button role="menuitem" onclick={() => openDialog('icon', deck)}><Icon name="image" size={20} /> Change icon</button>
                    <button role="menuitem" disabled title="Not available yet"><Icon name="settings" size={20} /> Deck options</button>
                    <button role="menuitem" disabled title="Export is not available yet"><Icon name="download" size={20} /> Export</button>
                    <div class="menu-divider" role="separator"></div>
                    <button role="menuitem" class="danger-action" onclick={() => openDialog('delete', deck)}><Icon name="delete" size={20} /> Delete</button>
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
          {#if icons[session.deck.id]}<Emoji value={icons[session.deck.id]} />{:else}<Icon name="cards_stack" size={20} />{/if}
        </span>
        <bdi class="deck-title">{session.deck.name}</bdi>
      </h2>
    </header>
    {#if !session.cards.length}
      <div class="study-empty"><Icon name="cards_stack" size={44} /><h2>No cards in this deck yet.</h2><p>Add a card to see it here.</p>
        <button class="primary-button" onclick={() => openDialog('card', session!.deck)}>ADD CARD</button></div>
    {:else if !card}
      <div class="study-empty"><Icon name="check" size={44} /><h2>You’ve reached the end.</h2>
        <p>This was a preview. No scheduling or review history was changed.</p>
        <button class="primary-button" onclick={() => { if (session) { session.index = 0; session.revealed = false; } }}>PREVIEW AGAIN</button>
        <button class="text-button" onclick={() => { view = 'decks'; }}>BACK TO DECKS</button></div>
    {:else}
      <div class="study-content">
        <p class="study-progress">Card {session.index + 1} of {session.cards.length}</p>
        {#if !entries.length}<p class="muted">This card has no content yet.</p>{/if}
        {#each entries as field, index (field.id)}
          {#if index === 0 || session.revealed}
            <section class="card-field" class:answer={index > 0} aria-label={field.name}>
              <div class="card-html">{@html sanitize(field.html)}</div>
            </section>
          {/if}
        {/each}
      </div>
      <footer class="study-footer">
        <p class="muted">Scheduling is not available yet. Your place is kept when you switch tabs.</p>
        {#if !session.revealed}<button class="primary-button" onclick={() => { if (session) session.revealed = true; }}>SHOW ANSWER</button>
        {:else}<button class="primary-button" onclick={advance}>NEXT CARD <Icon name="chevron_right" size={18} /></button>{/if}
      </footer>
    {/if}
  </section>
{/if}

<dialog bind:this={dialog} class="app-dialog" onclose={() => { modal = null; }}
        oncancel={(event) => { if (saving) event.preventDefault(); }} aria-labelledby="dialog-title">
  <header class="dialog-header">
    <h2 id="dialog-title">{modal === 'deck' ? 'Create deck' : modal === 'rename' ? 'Rename deck' : modal === 'delete' ? 'Delete deck' : modal === 'icon' ? 'Deck icon' : 'Add card'}</h2>
    <button class="icon-button" aria-label="Close dialog" disabled={saving} onclick={closeDialog}><Icon name="close" /></button>
  </header>
  <form onsubmit={(event) => { event.preventDefault(); void submit(); }}>
    {#if modal === 'deck' || modal === 'rename'}
      <label for="deck-name">Deck name</label>
      <input id="deck-name" bind:value={name} required placeholder="What would you like to learn?" autocomplete="off" />
    {/if}
    {#if modal === 'delete'}
      <p class="delete-explanation">Deleting <strong><bdi>{selectedDeck?.name}</bdi></strong> would permanently remove the deck and all of its cards.</p>
      <p class="muted delete-explanation">Deletion is not enabled yet.</p>
    {/if}
    {#if modal === 'deck' || modal === 'icon'}
      <label for="deck-icon">Emoji icon <span class="muted">(optional)</span></label>
      <div class="emoji-input"><input id="deck-icon" bind:value={emoji} maxlength="16" placeholder="No icon" autocomplete="off" /><button type="button" class="text-button" onclick={() => { emoji = ''; }}>REMOVE</button></div>
      <div class="emoji-picker" aria-label="Choose an emoji">
        {#each emojis as icon}<button type="button" class="icon-button" class:chosen={emoji === icon} aria-label={'Use ' + icon} onclick={() => { emoji = icon; }}><Emoji value={icon} /></button>{/each}
      </div>
    {:else if modal === 'card'}
      <p class="muted">Add to <bdi>{selectedDeck?.name}</bdi></p>
      {#if loadingType}<p role="status">Loading card type…</p>
      {:else if types['1']}
        <p class="type-label">Card type: {types['1'].name}</p>
        {#each types['1'].fieldDefinitions as { id, name: label } (id)}
          <label for={'field-' + id}>{label}</label><textarea id={'field-' + id} bind:value={fieldValues[id]} rows="3" placeholder="HTML content"></textarea>
        {/each}
        <label for="card-tags">Tags <span class="muted">(comma-separated)</span></label>
        <input id="card-tags" bind:value={tags} placeholder="language, vocabulary" />
      {/if}
    {/if}
    {#if formError}<p class="form-error" role="alert">{formError}</p>{/if}
    <footer class="dialog-actions">
      <button type="button" class="text-button" disabled={saving} onclick={closeDialog}>CANCEL</button>
      <button type="submit" class="primary-button" class:danger-button={modal === 'delete'} disabled={saving || modal === 'delete' || (modal === 'card' && (loadingType || !types['1']))}>
        {saving ? 'SAVING…' : modal === 'deck' ? 'CREATE DECK' : modal === 'rename' ? 'RENAME' : modal === 'delete' ? 'DELETE DECK' : modal === 'icon' ? 'SAVE ICON' : 'ADD CARD'}
      </button>
    </footer>
  </form>
</dialog>
