<script lang="ts">
  import { onMount, tick, untrack } from 'svelte';
  import { Button, Dialog, Divider, Menu, MenuItem, TextFieldOutlined, snackbar } from 'm3-svelte';
  import { materialIcon } from '../lib/materialIcons';
  import { sanitize, cardPresentation } from '../lib/cardContent';
  import { isValidDeckIcon } from '../lib/emoji';
  import Icon from './Icon.svelte';
  import Emoji from './Emoji.svelte';
  import { request, readStored, writeStored, type Deck, type DeckOptionsGroup, type ReviewCounts, type Card, type CardType, type ScheduledReview } from '../lib/api';

  let { active = true }: { active?: boolean } = $props();
  type Session = { deck: Deck; card: Card | null; reviewed: number; revealed: boolean };
  type SavedSession = {
    deckId: string; cardId?: string; lastReviewDate?: number | null;
    reviewed?: number; revealed: boolean; view: string;
  };
  type CardPosition = Pick<SavedSession, 'cardId' | 'lastReviewDate' | 'revealed'>;
  let decks = $state<Deck[]>([]);
  let counts = $state<Record<string, ReviewCounts> | null>(null);
  let countsVersion = 0;
  let types = $state<Record<string, CardType>>({});
  let loading = $state(true);
  let loadFailed = $state(false);
  let view = $state<'decks' | 'study'>('decks');
  let session = $state<Session | null>(null);
  let loadingCard = $state(false);
  let loadingIntervals = $state(false);
  let submittingReview = $state(false);
  let reviewFailure = $state<'card' | 'intervals' | 'submission' | null>(null);
  let intervals = $state<ScheduledReview[]>([]);
  let cardVersion = 0;
  let intervalVersion = 0;
  let openMenu = $state<string | null>(null);
  let menuAbove = $state(false);
  let studyMenuOpen = $state(false);
  let ready = $state(false);
  let savedSession: SavedSession | null = null;
  let modal = $state<'deck' | 'edit' | 'options' | 'delete' | 'end' | null>(null);
  let selectedDeck = $state<Deck | null>(null);
  let name = $state('');
  let emoji = $state('');
  let formError = $state('');
  let saving = $state(false);
  let options = $state<DeckOptionsGroup | null>(null);
  let newCardsPerDay = $state<number | undefined>(undefined);
  let maximumReviewsPerDay = $state<number | undefined>(undefined);
  let loadingOptions = $state(false);
  let optionsVersion = 0;
  let dialogOpen = $state(false);
  const dialogTitle = $derived(modal === 'deck' ? 'Create deck' : modal === 'options' ? 'Deck options' : modal === 'delete' ? 'Delete deck' : modal === 'end' ? 'End session?' : 'Edit deck');
  const countColumns = [{ label: 'New', key: 'newCards' }, { label: 'Learn', key: 'learning' }, { label: 'Due', key: 'due' }] as const;
  const ratings = [
    { key: '1', grade: 1, label: 'Again' },
    { key: '2', grade: 2, label: 'Hard' },
    { key: '3', grade: 3, label: 'Good' },
    { key: '4', grade: 4, label: 'Easy' }
  ];
  const card = $derived(session?.card ?? null);
  const entries = $derived.by(() => {
    if (!card) return [];
    return cardPresentation(types[card.cardTypeId]).map(field => ({ ...field, html: card.fields[field.id] ?? '' }));
  });

  function message(error: unknown) { return error instanceof Error ? error.message : 'Something went wrong.'; }

  async function loadDecks() {
    loading = true; loadFailed = false;
    try {
      decks = await request<Deck[]>('/api/decks?includeEmptyDefault=false');
      const saved = savedSession;
      savedSession = null;
      if (saved && typeof saved.deckId === 'string') {
        const deck = decks.find(deck => deck.id === saved.deckId);
        if (deck) void startSession(deck, saved);
      }
      ready = true;
    } catch (error) {
      loadFailed = true;
      if (active) snackbar(message(error), { Retry: () => void loadDecks() }, true, 8000);
    }
    finally { loading = false; }
  }

  async function loadCounts() {
    const version = ++countsVersion;
    try {
      const [result, visibleDecks] = await Promise.all([
        request<Record<string, ReviewCounts>>('/api/decks/review-counts'),
        view === 'decks' ? request<Deck[]>('/api/decks?includeEmptyDefault=false') : Promise.resolve(null)
      ]);
      if (version === countsVersion) {
        counts = result;
        if (visibleDecks) decks = visibleDecks;
      }
    } catch (error) {
      if (version !== countsVersion) return;
      counts = null;
      if (active) snackbar(message(error), { Retry: () => void loadCounts() }, true, 8000);
    }
  }

  $effect(() => {
    if (!active || !ready || view !== 'decks') return;
    untrack(() => void loadCounts());
    const timer = window.setInterval(() => void loadCounts(), 30000);
    const refresh = () => void loadCounts();
    window.addEventListener('focus', refresh);
    return () => {
      window.clearInterval(timer);
      window.removeEventListener('focus', refresh);
      ++countsVersion;
    };
  });

  function resetReviewRequests() {
    ++cardVersion;
    ++intervalVersion;
    loadingCard = false;
    loadingIntervals = false;
    reviewFailure = null;
    intervals = [];
    studyMenuOpen = false;
  }

  async function startSession(deck: Deck, saved?: SavedSession) {
    if (submittingReview || loadingCard) return;
    openMenu = null;
    resetReviewRequests();
    types = {};
    const reviewed = saved?.reviewed ?? 0;
    session = {
      deck, card: null,
      reviewed: Number.isSafeInteger(reviewed) && reviewed >= 0 ? reviewed : 0,
      revealed: false
    };
    if (saved) view = 'study';
    await loadNextCard(saved);
    if (!saved && session && !session.card && !reviewFailure) {
      const pending = (counts?.[deck.id]?.learning ?? 0) + (counts?.[deck.id]?.due ?? 0);
      session = null;
      if (active) snackbar(pending ? 'Remaining cards will become available later today' : 'No cards available for review', undefined, true);
      return;
    }
    view = 'study';
  }

  async function loadNextCard(position?: CardPosition) {
    if (!session || loadingCard || submittingReview) return;
    resetReviewRequests();
    const version = cardVersion;
    const currentSession = session;
    currentSession.card = null;
    currentSession.revealed = false;
    loadingCard = true;
    try {
      const next = await request<Card | null>('/api/decks/' + currentSession.deck.id + '/next-card');
      if (version !== cardVersion) return;
      if (next && !types[next.cardTypeId]) {
        const type = await request<CardType>('/api/card-types/' + next.cardTypeId);
        if (version !== cardVersion) return;
        types[next.cardTypeId] = type;
      }
      if (!next) await loadCounts();
      if (version !== cardVersion) return;
      currentSession.card = next;
      currentSession.revealed = !!next && position?.revealed === true
        && position.cardId === next.id && position.lastReviewDate === next.lastReviewDate;
    } catch (error) {
      if (version === cardVersion) {
        reviewFailure = 'card';
        if (active) snackbar(message(error), { Retry: () => { if (version === cardVersion) void loadNextCard(position); } }, true, 8000);
      }
    } finally {
      if (version === cardVersion) loadingCard = false;
    }
    if (version === cardVersion && currentSession.revealed) await loadIntervals();
  }

  async function loadIntervals() {
    if (!session?.revealed || !card || loadingCard || loadingIntervals || submittingReview) return;
    const currentCard = card;
    const version = ++intervalVersion;
    loadingIntervals = true;
    reviewFailure = null;
    intervals = [];
    try {
      const outcomes = await request<ScheduledReview[]>('/api/cards/' + currentCard.id + '/intervals');
      if (version !== intervalVersion) return;
      if (outcomes.length !== ratings.length || outcomes.some((outcome, index) =>
        outcome.grade !== ratings[index].grade || !Number.isFinite(outcome.interval) || outcome.interval <= 0)) {
        throw new Error('Zikron returned invalid review intervals.');
      }
      intervals = outcomes;
    } catch (error) {
      if (version === intervalVersion) {
        reviewFailure = 'intervals';
        if (active) snackbar(message(error), { Retry: () => { if (version === intervalVersion) refreshCard(); } }, true, 8000);
      }
    } finally {
      if (version === intervalVersion) loadingIntervals = false;
    }
  }

  function refreshCard() {
    if (!card) { void loadNextCard(); return; }
    void loadNextCard({ cardId: card.id, lastReviewDate: card.lastReviewDate, revealed: true });
  }

  async function rateAnswer(key: string) {
    const rating = ratings.find(rating => rating.key === key);
    if (!session?.revealed || !card || !rating || loadingCard || loadingIntervals || submittingReview
        || reviewFailure || intervals.length !== ratings.length) return;
    const currentSession = session;
    const currentCard = card;
    studyMenuOpen = false;
    submittingReview = true;
    try {
      await request<ScheduledReview>('/api/reviews', {
        cardId: currentCard.id, grade: rating.grade, expectedLastReviewDate: currentCard.lastReviewDate
      });
      currentSession.reviewed++;
      currentSession.card = null;
      currentSession.revealed = false;
      intervals = [];
    } catch (error) {
      reviewFailure = 'submission';
      if (active) snackbar(message(error), { Refresh: () => { if (session === currentSession && reviewFailure === 'submission') refreshCard(); } }, true, 8000);
      return;
    } finally {
      submittingReview = false;
    }
    await loadNextCard();
  }

  function revealAnswer() {
    if (!session || !card || loadingCard || submittingReview || session.revealed) return;
    session.revealed = true;
    void loadIntervals();
  }

  function formatInterval(seconds: number) {
    if (seconds < 60) return seconds + ' s';
    if (seconds < 3600) return Math.round(seconds / 60) + ' min';
    if (seconds < 86400) return Math.round(seconds / 3600) + ' h';
    const days = Math.round(seconds / 86400);
    return days + (days === 1 ? ' day' : ' days');
  }
  async function toggleStudyMenu() {
    studyMenuOpen = !studyMenuOpen;
    if (studyMenuOpen) {
      await tick();
      document.getElementById('study-options-menu')?.focus();
    }
  }

  async function openDialog(kind: 'deck' | 'edit' | 'options' | 'delete' | 'end', deck: Deck | null = null) {
    openMenu = null; studyMenuOpen = false; selectedDeck = deck;
    name = kind === 'edit' ? deck?.name ?? '' : '';
    emoji = deck?.icon ?? '';
    formError = ''; modal = kind;
    options = null;
    loadingOptions = kind === 'options';
    const version = ++optionsVersion;
    dialogOpen = true;
    await tick();
    if (kind === 'options' && deck) {
      try {
        const result = await request<DeckOptionsGroup>('/api/decks/' + deck.id + '/options');
        if (version !== optionsVersion) return;
        options = result;
        newCardsPerDay = result.config.newCardsPerDay;
        maximumReviewsPerDay = result.config.maximumReviewsPerDay;
      } catch (error) {
        if (version === optionsVersion) formError = message(error);
      } finally {
        if (version === optionsVersion) loadingOptions = false;
      }
      await tick();
      if (version === optionsVersion) document.querySelector<HTMLInputElement>('#review-dialog input:not(:disabled)')?.focus();
      return;
    }
    if (kind === 'delete' || kind === 'end') document.getElementById('cancel-review-dialog')?.focus();
    else document.querySelector<HTMLInputElement>('#review-dialog input')?.focus();
  }
  function closeDialog() { if (!saving) dialogOpen = false; }

  async function submit() {
    if (saving || (modal === 'options' && (loadingOptions || !options))) return;
    if (modal === 'end') {
      if (submittingReview) return;
      resetReviewRequests();
      session = null; view = 'decks'; dialogOpen = false;
      return;
    }
    saving = true; formError = '';
    try {
      if (modal === 'deck') {
        if (!name.trim()) throw new Error('Enter a deck name.');
        if (!isValidDeckIcon(emoji)) throw new Error('Enter a single emoji.');
        const deck = await request<Deck>('/api/decks', { name: name.trim(), icon: emoji });
        decks = [...decks, deck];
        snackbar('Deck created.', undefined, true);
      } else if (modal === 'edit' && selectedDeck) {
        const updatedName = name.trim();
        if (!updatedName) throw new Error('Enter a deck name.');
        if (!isValidDeckIcon(emoji)) throw new Error('Enter a single emoji.');
        const changes: Partial<Pick<Deck, 'name' | 'icon'>> = {};
        if (updatedName !== selectedDeck.name) changes.name = updatedName;
        if (emoji !== selectedDeck.icon) changes.icon = emoji;
        if (Object.keys(changes).length) {
          const deck = await request<Deck>('/api/decks/' + selectedDeck.id, changes, 'PATCH');
          decks = decks.map(item => item.id === deck.id ? deck : item);
          if (session?.deck.id === deck.id) session.deck = deck;
        }
        snackbar('Deck updated.', undefined, true);
      } else if (modal === 'options' && selectedDeck && options) {
        if (newCardsPerDay === undefined || maximumReviewsPerDay === undefined
            || ![newCardsPerDay, maximumReviewsPerDay].every(value =>
              Number.isInteger(value) && value >= 0 && value <= 2147483647)) {
          throw new Error('Enter nonnegative whole numbers for the daily limits.');
        }
        await request<DeckOptionsGroup>('/api/decks/' + selectedDeck.id + '/options', {
          newCardsPerDay, maximumReviewsPerDay
        }, 'PATCH');
        snackbar('Deck options saved.', undefined, true);
      } else if (modal === 'delete' && selectedDeck) {
        const id = selectedDeck.id;
        await request<void>('/api/decks/' + id, undefined, 'DELETE');
        decks = decks.filter(deck => deck.id !== id);
        if (session?.deck.id === id) {
          resetReviewRequests();
          session = null;
          view = 'decks';
        }
        window.dispatchEvent(new CustomEvent('zikron-deck-deleted', { detail: id }));
        snackbar('Deck deleted.', undefined, true);
      }
      void loadCounts();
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
    if (session.revealed && ratings.some(rating => rating.key === event.key)) {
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
      const id = (event as CustomEvent<string>).detail;
      if (card?.id === id && !submittingReview) void loadNextCard();
    };
    const updated = (event: Event) => {
      const changed = (event as CustomEvent<Card>).detail;
      if (!session || card?.id !== changed.id) return;
      if (card.lastReviewDate !== changed.lastReviewDate || card.deckId !== changed.deckId) {
        if (!submittingReview) void loadNextCard();
      } else {
        session.card = changed;
      }
    };
    window.addEventListener('zikron-card-deleted', deleted);
    window.addEventListener('zikron-card-updated', updated);
    savedSession = readStored<SavedSession | null>(sessionStorage, 'zikron.review-session', null);
    void loadDecks();
    return () => {
      window.removeEventListener('zikron-card-deleted', deleted);
      window.removeEventListener('zikron-card-updated', updated);
    };
  });
  $effect(() => {
    if (ready) writeStored(sessionStorage, 'zikron.review-session', session ? {
      deckId: session.deck.id, cardId: card?.id, lastReviewDate: card?.lastReviewDate,
      reviewed: session.reviewed, revealed: session.revealed, view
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
    <div class="deck-table" role="table" aria-label="Your decks">
      <div role="rowgroup">
        <div class="deck-grid deck-table-head" role="row">
          <span role="columnheader" class="deck-column-heading">Deck</span>
          {#each countColumns as column}<span role="columnheader">{column.label}</span>{/each}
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
          {#each decks as deck (deck.id)}
            <div class="deck-grid deck-row" role="row">
              <div class="deck-name" role="cell">
                <span class="deck-icon">
                  {#if deck.icon}<Emoji value={deck.icon} />{:else}<Icon name="cards_stack" />{/if}
                </span>
                <span class="deck-title" dir="auto">{deck.name}</span>
              </div>
              {#each countColumns as column}
                <span role="cell" class="deck-count" class:zero={!counts?.[deck.id]?.[column.key]} data-label={column.label}>
                  {counts === null ? '–' : (counts[deck.id]?.[column.key] ?? 0).toLocaleString()}
                </span>
              {/each}
              <div role="cell" class="study-action">
                <Button variant="tonal" onclick={() => startSession(deck)}>
                  Study now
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
                      <MenuItem icon={materialIcon('settings')} onclick={() => openDialog('options', deck)}>Deck options</MenuItem>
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
  </section>
{:else if session}
  <section class="study-panel" aria-label={'Study ' + session.deck.name}>
    <header class="study-header">
      <h2 class="deck-name study-deck-name">
        <span class="study-deck-icon">
          {#if session.deck.icon}<Emoji value={session.deck.icon} />{:else}<Icon name="cards_stack" />{/if}
        </span>
        <bdi class="deck-title">{session.deck.name}</bdi>
      </h2>
      <div class="study-header-actions">
        <p class="study-progress">{session.reviewed} reviewed</p>
        <Button variant="outlined" disabled={submittingReview} onclick={() => openDialog('end')}>End session</Button>
      </div>
    </header>
    {#if loadingCard}
      <div class="study-empty" role="status"><p>Loading next card…</p></div>
    {:else if reviewFailure === 'card'}
      <div class="study-empty">
        <h2>Could not load the next card.</h2>
        <Button onclick={() => loadNextCard()}>Try again</Button>
      </div>
    {:else if !card}
      {@const pending = (counts?.[session.deck.id]?.learning ?? 0) + (counts?.[session.deck.id]?.due ?? 0)}
      <div class="study-empty">
        <Icon name={pending ? 'calendar_clock' : 'check'} size={44} />
        <h2>{pending ? 'Nothing is due right now.' : "You're caught up."}</h2>
        <p>{pending ? 'Short-interval repetitions are scheduled for later today. Check again in a little while.' : 'No cards are available to review right now.'}</p>
        <Button onclick={() => loadNextCard()}>Check again</Button>
      </div>
    {:else}
      <div class="study-content">
        {#if !entries.length}<p class="muted">This card has no content yet.</p>{/if}
        {#each entries as field (field.id)}
          {#if !field.answer || session.revealed}
            <section class="card-field" class:answer={field.separator} aria-label={field.name}>
              <div class="card-html" dir="auto">{@html sanitize(field.html)}</div>
            </section>
          {/if}
        {/each}
      </div>
      <footer class="study-footer">
        <div class="study-rating-controls">
          {#if !session.revealed}
            <Button size="m" onclick={revealAnswer} aria-keyshortcuts="Space">Show answer</Button>
          {:else if reviewFailure === 'submission'}
            <Button onclick={refreshCard}>Refresh card</Button>
          {:else if reviewFailure === 'intervals'}
            <Button onclick={refreshCard}>Retry intervals</Button>
          {:else if loadingIntervals || intervals.length !== ratings.length}
            <p role="status" class="muted">Calculating intervals…</p>
          {:else}
            <div class="study-ratings" role="group" aria-label="Rate your answer" aria-busy={submittingReview}>
              {#each ratings as rating (rating.grade)}
                {@const interval = formatInterval(intervals[rating.grade - 1].interval)}
                <div class="study-rating">
                  <span class="rating-interval">{interval}</span>
                  <Button variant="tonal" style="width: 100%; min-width: 0; padding-inline: 8px;" aria-label={rating.label + ', ' + interval} title={rating.label + ' (' + rating.key + (rating.key === '3' ? ' or Space' : '') + ')'} aria-keyshortcuts={rating.key + (rating.key === '3' ? ' Space' : '')} disabled={submittingReview} onclick={() => rateAnswer(rating.key)}>{rating.label}</Button>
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
  onclose={() => { modal = null; ++optionsVersion; }} oncancel={(event) => { if (saving) event.preventDefault(); }}>
  <form id="review-form" class="form-stack" onsubmit={(event) => { event.preventDefault(); void submit(); }}>
    {#if modal === 'deck' || modal === 'edit'}
      <TextFieldOutlined label="Deck name" bind:value={name} required autocomplete="off" disabled={saving} />
    {/if}
    {#if modal === 'options'}
      <p class="deck-options-name"><bdi>{selectedDeck?.name}</bdi></p>
      {#if loadingOptions}
        <p class="muted" role="status">Loading deck options…</p>
      {:else if options}
        <section class="deck-options-section" aria-labelledby="daily-limits-heading">
          <h2 id="daily-limits-heading">Daily limits</h2>
          <div class="deck-option-row">
            <label for="new-cards-per-day">New cards per day</label>
            <input id="new-cards-per-day" type="number" min="0" max="2147483647" step="1"
              bind:value={newCardsPerDay} required disabled={saving} />
          </div>
          <div class="deck-option-row">
            <label for="maximum-reviews-per-day">Maximum reviews per day</label>
            <input id="maximum-reviews-per-day" type="number" min="0" max="2147483647" step="1"
              bind:value={maximumReviewsPerDay} required disabled={saving} />
          </div>
        </section>
        <section class="deck-options-section" aria-labelledby="scheduling-heading">
          <h2 id="scheduling-heading">Scheduling</h2>
          <div class="deck-option-row">
            <label for="learning-steps">Learning steps</label>
            <input id="learning-steps" value={options.scheduling.learningSteps.map(delay => delay / 60 + 'm').join(' ')} disabled />
          </div>
          <div class="deck-option-row">
            <label for="learn-ahead-limit">Learn-ahead limit</label>
            <input id="learn-ahead-limit" value={options.scheduling.learnAheadLimit / 60 + 'm'} disabled />
          </div>
          <div class="deck-option-row">
            <label for="desired-retention">Desired retention</label>
            <input id="desired-retention" value={(options.scheduling.desiredRetention * 100).toLocaleString() + '%'} disabled />
          </div>
          <div class="deck-option-row">
            <label for="fsrs-parameters">FSRS parameters</label>
            <textarea id="fsrs-parameters" value={options.scheduling.fsrsParameters.join(', ')} rows={6} disabled></textarea>
          </div>
        </section>
      {/if}
    {:else if modal === 'end'}
      <p>End the current review session? Your submitted reviews are already saved.</p>
    {:else if modal === 'delete'}
      <p>Deleting <strong><bdi>{selectedDeck?.name}</bdi></strong> will permanently remove the deck and all of its cards.</p>
    {/if}
    {#if modal === 'deck' || modal === 'edit'}
      <div class="emoji-input">
        <TextFieldOutlined label="Emoji icon (optional)" bind:value={emoji} autocomplete="off" disabled={saving} />
        <Button variant="text" onclick={() => { emoji = ''; }} disabled={saving}>Remove</Button>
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
      <Button type="submit" form="review-form" disabled={saving || (modal === 'options' && (loadingOptions || !options))}>
        {saving ? 'Saving…' : modal === 'deck' ? 'Create deck' : 'Save changes'}
      </Button>
    {/if}
  {/snippet}
</Dialog>
