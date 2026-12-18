<script lang="ts">
  import { onMount, tick, untrack } from 'svelte';
  import {
    Button,
    Dialog,
    Divider,
    FAB,
    LinearProgress,
    Menu,
    MenuItem,
    TextFieldOutlined,
    snackbar
  } from 'm3-svelte';
  import { materialIcon } from '../lib/materialIcons';
  import { sanitize, cardPresentation } from '../lib/cardContent';
  import Icon from './Icon.svelte';
  import CsvImportDialog from './CsvImportDialog.svelte';
  import {
    encodeIntegerId,
    request,
    readStored,
    writeStored,
    type Deck,
    type DeckOptionsGroup,
    type ReviewCounts,
    type Card,
    type Template,
    type ScheduledReview,
    type ReviewBatch,
    type ReviewReceipt,
    HttpError
  } from '../lib/api';

  let { active = true, onEditCard }: { active?: boolean; onEditCard: (id: string) => void } =
    $props();
  type Session = {
    deck: Deck;
    card: Card | null;
    revealed: boolean;
    completedNew: number;
    completedDue: number;
    progress: ReviewCounts | null;
    endReason: 'finished' | null;
  };
  type SavedSession = {
    deckId: string;
    cardId?: string;
    lastReviewDate?: number | null;
    revealed: boolean;
    completedNew?: number;
    completedDue?: number;
    progress?: ReviewCounts | null;
    endReason?: Session['endReason'] | 'manual';
  };
  type CardPosition = Pick<SavedSession, 'cardId' | 'lastReviewDate' | 'revealed'> & {
    version?: string;
    templateRevision?: string;
  };
  let decks = $state<Deck[]>([]);
  const deckNameOrder = new Intl.Collator(undefined, { sensitivity: 'accent' });
  const orderedDecks = $derived([...decks].sort((a, b) => deckNameOrder.compare(a.name, b.name)));
  let counts = $state<Record<string, ReviewCounts> | null>(null);
  let countsVersion = 0;
  type CachedCard = { card: Card; version: string };
  type GradeInput = {
    id: string;
    card: Card;
    version: string;
    templateRevision?: string;
    grade: number;
  };
  type Submission = { input: GradeInput; body: string; cardCache: Map<string, CachedCard> };
  let cardCache = new Map<string, CachedCard>();
  let templates = new Map<string, Template>();
  // The backend chooses the next card. The map holds the payloads it prefetched.
  let prefetchedCardId: string | null = null;
  let nextIntervals: ScheduledReview[] = [];
  let cacheGeneration = 0;
  let queuedGrade = $state<GradeInput | null>(null);
  let pendingSubmission = $state.raw<Submission | null>(null);
  let submittingReview = $state(false);
  const reviewLocked = $derived(submittingReview || pendingSubmission !== null);
  let presentedTemplate = $state<Template | undefined>(undefined);
  let loading = $state(true);
  let loadFailed = $state(false);
  let view = $state<'decks' | 'study'>('decks');
  let session = $state<Session | null>(null);
  let loadingCard = $state(false);
  let loadingIntervals = $state(false);
  let reviewFailure = $state<'card' | 'intervals' | 'submission' | null>(null);
  let intervals = $state<ScheduledReview[]>([]);
  let cardRequestVersion = 0;
  let intervalRequestVersion = 0;
  let openMenu = $state<string | null>(null);
  let deckActionsOpen = $state(false);
  let menuAbove = $state(false);
  let studyMenuOpen = $state(false);
  let ready = $state(false);
  let savedSession: SavedSession | null = null;
  const dialogTitles = {
    deck: 'Create deck',
    edit: 'Edit deck',
    options: 'Deck options',
    delete: 'Delete deck',
    end: 'End session?'
  };
  type DeckDialog = keyof typeof dialogTitles;
  let modal = $state<DeckDialog | null>(null);
  let selectedDeck = $state<Deck | null>(null);
  let name = $state('');
  let deckIcon = $state('');
  let formError = $state('');
  let saving = $state(false);
  let options = $state<DeckOptionsGroup | null>(null);
  let newCardsPerDay = $state<number | undefined>(undefined);
  let maximumReviewsPerDay = $state<number | undefined>(undefined);
  let loadingOptions = $state(false);
  let optionsVersion = 0;
  let dialogOpen = $state(false);
  let importOpen = $state(false);
  const dialogTitle = $derived(dialogTitles[modal ?? 'edit']);
  const countColumns = [
    { label: 'New', key: 'newCards' },
    { label: 'Learning', key: 'learning' },
    { label: 'Due', key: 'due' }
  ] as const;
  const cardPhases = [
    { label: 'New card', icon: 'fiber_new' },
    { label: 'Learning', icon: 'school' },
    { label: 'Due review', icon: 'calendar_clock' }
  ] as const;
  const ratings = [
    { key: '1', grade: 1, label: 'Again' },
    { key: '2', grade: 2, label: 'Hard' },
    { key: '3', grade: 3, label: 'Good' },
    { key: '4', grade: 4, label: 'Easy' }
  ];
  const card = $derived(session?.card ?? null);
  const entries = $derived.by(() => {
    if (!card) return [];
    return cardPresentation(presentedTemplate).map(field => ({
      ...field,
      html: card.fields[field.id] ?? ''
    }));
  });

  function remainingNew(progress: ReviewCounts | null) {
    return progress ? Math.max(0, progress.newTotal - progress.newCompleted) : null;
  }

  function remainingDue(progress: ReviewCounts | null) {
    return progress ? Math.max(0, progress.dueTotal - progress.dueCompleted) : null;
  }

  function remainingTotal(progress: ReviewCounts | null) {
    return progress ? (remainingNew(progress) ?? 0) + (remainingDue(progress) ?? 0) : null;
  }

  function countText(value: number | null) {
    return value === null ? '–' : value.toLocaleString();
  }

  function fraction(completed: number, total: number) {
    return total === 0 ? countText(null) : completed.toLocaleString() + '/' + countText(total);
  }

  function dailyCount(progress: ReviewCounts | undefined, key: 'newCards' | 'learning' | 'due') {
    if (!progress) return countText(null);
    if (key === 'newCards') return fraction(progress.newCompleted, progress.newTotal);
    if (key === 'due') return fraction(progress.dueCompleted, progress.dueTotal);
    return countText(progress.learning || null);
  }

  function message(error: unknown) {
    return error instanceof Error ? error.message : 'Something went wrong.';
  }

  async function loadDecks() {
    loading = true;
    loadFailed = false;
    try {
      decks = await request<Deck[]>('/api/decks?includeEmptyDefault=false');
      const saved = savedSession;
      savedSession = null;
      if (saved && saved.endReason !== 'manual' && typeof saved.deckId === 'string') {
        const deck = decks.find(deck => deck.id === saved.deckId);
        if (deck) void startSession(deck, saved);
      }
      ready = true;
    } catch (error) {
      loadFailed = true;
      if (active) snackbar(message(error), { Retry: () => void loadDecks() }, true, 8000);
    } finally {
      loading = false;
    }
  }

  async function loadCounts() {
    const version = ++countsVersion;
    try {
      const [result, visibleDecks] = await Promise.all([
        request<Record<string, ReviewCounts>>('/api/decks/review-counts'),
        view === 'decks'
          ? request<Deck[]>('/api/decks?includeEmptyDefault=false')
          : Promise.resolve(null)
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
    // Invalidate responses from the previous session or card.
    ++cardRequestVersion;
    ++intervalRequestVersion;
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
    clearBatch();
    const validCount = (value: number | undefined) =>
      Number.isSafeInteger(value) && value! >= 0 ? value! : 0;
    const endReason = saved?.endReason === 'finished' ? saved.endReason : null;
    session = {
      deck,
      card: null,
      revealed: false,
      completedNew: validCount(saved?.completedNew),
      completedDue: validCount(saved?.completedDue),
      progress: saved?.progress ?? counts?.[deck.id] ?? null,
      endReason
    };
    if (saved) view = 'study';
    if (endReason !== null) return;
    await loadNextCard(saved);
    if (!saved && session && !session.card && !reviewFailure) {
      const pending = remainingTotal(session.progress);
      session = null;
      if (active)
        snackbar(
          pending
            ? 'Remaining cards will become available later today'
            : 'No cards available for review',
          undefined,
          true
        );
      return;
    }
    if (session) view = 'study';
  }

  function clearBatch() {
    cardCache = new Map();
    templates = new Map();
    prefetchedCardId = null;
    nextIntervals = [];
    ++cacheGeneration;
  }

  function finishSession(currentSession: Session) {
    currentSession.endReason = 'finished';
    currentSession.card = null;
    currentSession.revealed = false;
  }

  function backToDecks() {
    resetReviewRequests();
    clearBatch();
    queuedGrade = null;
    session = null;
    view = 'decks';
  }

  function showCard(
    currentSession: Session,
    current: Card | null,
    estimates: ScheduledReview[],
    revealed: boolean
  ) {
    ++intervalRequestVersion;
    loadingIntervals = false;
    reviewFailure = null;
    presentedTemplate = current ? templates.get(current.templateId) : undefined;
    currentSession.card = current;
    currentSession.revealed = revealed;
    intervals = estimates;
  }

  function applyBatch(
    currentSession: Session,
    batch: ReviewBatch,
    previousCache: Map<string, CachedCard>,
    position?: CardPosition
  ) {
    const updatedCache = new Map<string, CachedCard>();
    // The server omits the payload when we already have that version of the card.
    for (const entry of batch.cards) {
      const existing = previousCache.get(entry.id);
      if (entry.card) updatedCache.set(entry.id, { card: entry.card, version: entry.version });
      else if (existing?.version === entry.version) updatedCache.set(entry.id, existing);
      else throw new Error('Review data changed. Refresh the card to continue.');
    }
    cardCache = updatedCache;
    templates = new Map(batch.templates.map(template => [template.id, template]));
    prefetchedCardId = batch.nextId;
    nextIntervals = prefetchedCardId ? (batch.intervals[prefetchedCardId] ?? []) : [];
    currentSession.progress = batch.progress;
    if (counts) counts = { ...counts, [currentSession.deck.id]: batch.progress };
    const current = batch.currentId ? (cardCache.get(batch.currentId)?.card ?? null) : null;
    const revealed =
      !!current &&
      position?.revealed === true &&
      position.cardId === current.id &&
      position.lastReviewDate === current.lastReviewDate &&
      (position.version === undefined || cardCache.get(current.id)?.version === position.version) &&
      (position.templateRevision === undefined ||
        templates.get(current.templateId)?.revision === position.templateRevision);
    showCard(currentSession, current, current ? (batch.intervals[current.id] ?? []) : [], revealed);
    if (!current && view === 'study') finishSession(currentSession);
  }

  async function loadNextCard(position?: CardPosition) {
    if (!session || session.endReason !== null || loadingCard || reviewLocked) return;
    resetReviewRequests();
    const version = cardRequestVersion;
    const currentSession = session;
    loadingCard = true;
    try {
      const batch = await request<ReviewBatch>(
        '/api/decks/' + currentSession.deck.id + '/review-batch'
      );
      if (version === cardRequestVersion) applyBatch(currentSession, batch, new Map(), position);
    } catch (error) {
      if (version === cardRequestVersion) {
        reviewFailure = 'card';
        if (active)
          snackbar(
            message(error),
            {
              Retry: () => {
                if (version === cardRequestVersion) void loadNextCard(position);
              }
            },
            true,
            8000
          );
      }
    } finally {
      if (version === cardRequestVersion) loadingCard = false;
    }
  }

  async function loadIntervals() {
    if (!card || loadingCard || loadingIntervals || intervals.length === ratings.length) return;
    const version = ++intervalRequestVersion;
    loadingIntervals = true;
    reviewFailure = null;
    try {
      const outcomes = await request<ScheduledReview[]>('/api/cards/' + card.id + '/intervals');
      if (version !== intervalRequestVersion) return;
      if (
        outcomes.length !== ratings.length ||
        outcomes.some(
          (outcome, index) =>
            outcome.grade !== ratings[index].grade ||
            !Number.isFinite(outcome.interval) ||
            outcome.interval <= 0
        )
      ) {
        throw new Error('Zikron returned invalid review intervals.');
      }
      intervals = outcomes;
    } catch (error) {
      if (version === intervalRequestVersion) {
        reviewFailure = 'intervals';
        if (active)
          snackbar(
            message(error),
            {
              Retry: () => {
                if (version === intervalRequestVersion) void loadIntervals();
              }
            },
            true,
            8000
          );
      }
    } finally {
      if (version === intervalRequestVersion) loadingIntervals = false;
    }
  }

  function refreshCard() {
    if (reviewLocked) return;
    void loadNextCard(
      card ? { cardId: card.id, lastReviewDate: card.lastReviewDate, revealed: true } : undefined
    );
  }

  function newReviewId() {
    // Loopback HTTP and private HTTPS both support getRandomValues.
    const bytes = crypto.getRandomValues(new Uint8Array(16));
    bytes[6] = (bytes[6] & 15) | 64;
    bytes[8] = (bytes[8] & 63) | 128;
    const hex = Array.from(bytes, byte => byte.toString(16).padStart(2, '0')).join('');
    return [
      hex.slice(0, 8),
      hex.slice(8, 12),
      hex.slice(12, 16),
      hex.slice(16, 20),
      hex.slice(20)
    ].join('-');
  }

  function rateAnswer(key: string) {
    const rating = ratings.find(rating => rating.key === key);
    if (
      !session?.revealed ||
      !card ||
      !rating ||
      loadingCard ||
      loadingIntervals ||
      reviewFailure ||
      queuedGrade ||
      intervals.length !== ratings.length
    )
      return;
    if (pendingSubmission?.input.card.id === card.id || (pendingSubmission && !submittingReview))
      return;
    const snapshot = cardCache.get(card.id);
    if (!snapshot) return;
    const input = {
      id: newReviewId(),
      card: snapshot.card,
      version: snapshot.version,
      templateRevision: presentedTemplate?.revision,
      grade: rating.grade
    };
    // The next card is already on screen. Hold its grade until the previous save completes.
    if (submittingReview) queuedGrade = input;
    else beginSubmission(session, input);
  }

  function beginSubmission(currentSession: Session, input: GradeInput) {
    studyMenuOpen = false;
    const next = prefetchedCardId ? cardCache.get(prefetchedCardId)?.card : undefined;
    if (next) showCard(currentSession, next, nextIntervals, false);
    prefetchedCardId = null;
    nextIntervals = [];
    const cachedCards = Object.fromEntries(
      [...cardCache].map(([id, entry]) => [id, entry.version])
    );
    const body =
      '{"cardId":' +
      JSON.stringify(input.card.id) +
      ',"grade":' +
      input.grade +
      ',"expectedLastReviewDate":' +
      JSON.stringify(input.card.lastReviewDate) +
      ',"expectedDeckId":' +
      encodeIntegerId(currentSession.deck.id) +
      ',"reviewId":' +
      JSON.stringify(input.id) +
      (next ? ',"displayedCardId":' + JSON.stringify(next.id) : '') +
      ',"cachedCards":' +
      JSON.stringify(cachedCards) +
      '}';
    pendingSubmission = { input, body, cardCache };
    void sendGrade(currentSession, pendingSubmission);
  }

  async function submitWithRetry(body: string) {
    // Resend the same review ID so a lost receipt cannot cause a second grade.
    const retryDelays = [300, 900];
    for (let attempt = 0; ; ++attempt) {
      try {
        return await request<ReviewReceipt>(
          '/api/reviews',
          undefined,
          'POST',
          AbortSignal.timeout(6000),
          body
        );
      } catch (error) {
        const delay = retryDelays[attempt];
        if (!isRetryable(error) || delay === undefined) throw error;
        await new Promise(resolve => setTimeout(resolve, delay));
      }
    }
  }

  function isRetryable(error: unknown) {
    return (
      !(error instanceof HttpError) ||
      error.status >= 500 ||
      error.status === 408 ||
      error.status === 429
    );
  }

  async function sendGrade(currentSession: Session, submission: Submission) {
    if (submittingReview) return;
    submittingReview = true;
    reviewFailure = null;
    const generation = cacheGeneration;
    let receipt: ReviewReceipt;
    try {
      receipt = await submitWithRetry(submission.body);
    } catch (error) {
      if (session === currentSession) {
        if (!isRetryable(error)) {
          pendingSubmission = null;
          queuedGrade = null;
        }
        reviewFailure = 'submission';
        if (active)
          snackbar(
            message(error),
            { [pendingSubmission ? 'Retry' : 'Refresh']: retryOrRefresh },
            true,
            8000
          );
      }
      return;
    } finally {
      submittingReview = false;
    }
    if (session !== currentSession) return;
    pendingSubmission = null;
    if (receipt.completedPhase === 0) currentSession.completedNew++;
    else if (receipt.completedPhase === 2) currentSession.completedDue++;
    const shown = {
      cardId: card?.id,
      lastReviewDate: card?.lastReviewDate,
      revealed: currentSession.revealed,
      version: card ? submission.cardCache.get(card.id)?.version : undefined,
      templateRevision: presentedTemplate?.revision
    };
    try {
      if (generation === cacheGeneration)
        applyBatch(currentSession, receipt.batch, submission.cardCache, shown);
      else await loadNextCard(shown);
    } catch (error) {
      queuedGrade = null;
      reviewFailure = 'card';
      if (active) snackbar(message(error), { Refresh: refreshCard }, true, 8000);
      return;
    }
    if (session !== currentSession) return;
    const bufferedGrade = queuedGrade;
    queuedGrade = null;
    if (bufferedGrade && !reviewFailure) {
      if (
        card?.id === bufferedGrade.card.id &&
        cardCache.get(card.id)?.version === bufferedGrade.version &&
        presentedTemplate?.revision === bufferedGrade.templateRevision &&
        currentSession.revealed
      ) {
        beginSubmission(currentSession, bufferedGrade);
      } else if (active) {
        snackbar('The next card changed. Please rate it again.', undefined, true);
      }
    }
  }

  function retryOrRefresh() {
    if (session && pendingSubmission) void sendGrade(session, pendingSubmission);
    else refreshCard();
  }

  function revealAnswer() {
    if (!session || !card || loadingCard || session.revealed || reviewFailure === 'submission')
      return;
    session.revealed = true;
    if (!intervals.length && !reviewFailure) void loadIntervals();
  }

  function formatInterval(seconds: number) {
    if (seconds < 60) return seconds + ' s';
    if (seconds < 3600) return Math.round(seconds / 60) + ' min';
    if (seconds < 86400) return Math.round(seconds / 3600) + ' h';
    const days = Math.round(seconds / 86400);
    return days + (days === 1 ? ' day' : ' days');
  }

  function editCurrentCard() {
    if (!card || reviewLocked) return;
    studyMenuOpen = false;
    onEditCard(card.id);
  }

  async function toggleStudyMenu() {
    studyMenuOpen = !studyMenuOpen;
    if (studyMenuOpen) {
      await tick();
      document.getElementById('study-options-menu')?.focus();
    }
  }

  async function openDialog(kind: DeckDialog, deck: Deck | null = null) {
    openMenu = null;
    studyMenuOpen = false;
    selectedDeck = deck;
    name = kind === 'edit' ? (deck?.name ?? '') : '';
    deckIcon = deck?.icon ?? '';
    formError = '';
    modal = kind;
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
      if (version === optionsVersion)
        document.querySelector<HTMLInputElement>('#review-dialog input:not(:disabled)')?.focus();
      return;
    }
    if (kind === 'delete' || kind === 'end')
      document.getElementById('cancel-review-dialog')?.focus();
    else document.querySelector<HTMLInputElement>('#review-dialog input')?.focus();
  }

  function closeDialog() {
    if (!saving) dialogOpen = false;
  }

  async function submit() {
    if (saving || (modal === 'options' && (loadingOptions || !options))) return;
    if (modal === 'end') {
      if (reviewLocked || !session) return;
      dialogOpen = false;
      backToDecks();
      return;
    }
    saving = true;
    formError = '';
    try {
      if (modal === 'deck') {
        if (!name.trim()) throw new Error('Enter a deck name.');
        const deck = await request<Deck>('/api/decks', { name: name.trim(), icon: deckIcon });
        decks = [...decks, deck];
        snackbar('Deck created.', undefined, true);
      } else if (modal === 'edit' && selectedDeck) {
        const updatedName = name.trim();
        if (!updatedName) throw new Error('Enter a deck name.');
        const changes: Partial<Pick<Deck, 'name' | 'icon'>> = {};
        if (updatedName !== selectedDeck.name) changes.name = updatedName;
        if (deckIcon !== selectedDeck.icon) changes.icon = deckIcon;
        if (Object.keys(changes).length) {
          const deck = await request<Deck>('/api/decks/' + selectedDeck.id, changes, 'PATCH');
          decks = decks.map(item => (item.id === deck.id ? deck : item));
          if (session?.deck.id === deck.id) session.deck = deck;
        }
        snackbar('Deck updated.', undefined, true);
      } else if (modal === 'options' && selectedDeck && options) {
        if (
          newCardsPerDay === undefined ||
          maximumReviewsPerDay === undefined ||
          ![newCardsPerDay, maximumReviewsPerDay].every(
            value => Number.isInteger(value) && value >= 0 && value <= 2147483647
          )
        ) {
          throw new Error('Enter nonnegative whole numbers for the daily limits.');
        }
        await request<DeckOptionsGroup>(
          '/api/decks/' + selectedDeck.id + '/options',
          {
            newCardsPerDay,
            maximumReviewsPerDay
          },
          'PATCH'
        );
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
      saving = false;
      dialogOpen = false;
    } catch (error) {
      formError = message(error);
    } finally {
      saving = false;
    }
  }

  async function toggleDeckActions() {
    deckActionsOpen = !deckActionsOpen;
    if (deckActionsOpen) {
      openMenu = null;
      await tick();
      if (deckActionsOpen)
        document.querySelector<HTMLButtonElement>('#mobile-deck-actions button')?.focus();
    }
  }

  function closeDeckActions() {
    deckActionsOpen = false;
    document.getElementById('review-add-trigger')?.focus();
  }

  function outsideMenu(event: PointerEvent | TouchEvent) {
    if (!openMenu && !deckActionsOpen && !studyMenuOpen) return;
    const target = event.target instanceof Element ? event.target : null;
    if (!target?.closest('.deck-menu')) openMenu = null;
    if (!target?.closest('.review-fab')) deckActionsOpen = false;
    if (!target?.closest('.study-more')) studyMenuOpen = false;
  }

  function keydown(event: KeyboardEvent) {
    if (event.key === 'Escape' && deckActionsOpen) {
      closeDeckActions();
      event.preventDefault();
      return;
    }
    if (
      openMenu &&
      event.target instanceof Element &&
      event.target.closest('.deck-menu .context-menu')
    )
      menuKey(event);
    if (event.key === 'Escape' && openMenu) {
      document.getElementById('deck-options-' + openMenu)?.focus();
      openMenu = null;
    }
    if (event.key === 'Escape' && studyMenuOpen) {
      studyMenuOpen = false;
      document.getElementById('study-options-trigger')?.focus();
      event.preventDefault();
      return;
    }
    const target = event.target instanceof Element ? event.target : null;
    if (
      !active ||
      view !== 'study' ||
      !session ||
      !card ||
      modal ||
      openMenu ||
      studyMenuOpen ||
      event.defaultPrevented ||
      event.repeat ||
      event.ctrlKey ||
      event.altKey ||
      event.metaKey ||
      target?.closest('input, textarea, select, a, [contenteditable]')
    )
      return;
    if (session.revealed && ratings.some(rating => rating.key === event.key)) {
      event.preventDefault();
      rateAnswer(event.key);
    } else if (
      event.code === 'Space' &&
      (!target?.closest('button') || target.closest('.study-rating-controls'))
    ) {
      event.preventDefault();
      if (session.revealed) rateAnswer('3');
      else revealAnswer();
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
    const next =
      event.key === 'Home'
        ? 0
        : event.key === 'End'
          ? buttons.length - 1
          : (index + (event.key === 'ArrowDown' ? 1 : -1) + buttons.length) % buttons.length;
    buttons[next]?.focus();
  }

  $effect(() => {
    if (!active) {
      openMenu = null;
      studyMenuOpen = false;
    }
    if (!active || view !== 'decks') deckActionsOpen = false;
  });

  onMount(() => {
    const refreshBatch = () => {
      clearBatch();
      if (!session || session.endReason !== null || reviewLocked) return;
      const position = {
        cardId: card?.id,
        lastReviewDate: card?.lastReviewDate,
        revealed: session.revealed
      };
      if (loadingCard) resetReviewRequests();
      void loadNextCard(position);
    };
    const deleted = (event: Event) => {
      const id = (event as CustomEvent<string>).detail;
      if (cardCache.has(id) || loadingCard || pendingSubmission) refreshBatch();
    };
    const updated = (event: Event) => {
      const changed = (event as CustomEvent<Card>).detail;
      if (cardCache.has(changed.id) || loadingCard || pendingSubmission) refreshBatch();
    };
    const templateChanged = () => refreshBatch();
    const resume = () => {
      if (
        active &&
        session &&
        session.endReason === null &&
        !reviewLocked &&
        !loadingCard &&
        !queuedGrade
      )
        refreshBatch();
    };
    window.addEventListener('focus', resume);
    window.addEventListener('zikron-template-changed', templateChanged);
    window.addEventListener('zikron-card-deleted', deleted);
    window.addEventListener('zikron-card-updated', updated);
    savedSession = readStored<SavedSession | null>(sessionStorage, 'zikron.review-session', null);
    void loadDecks();
    return () => {
      window.removeEventListener('focus', resume);
      window.removeEventListener('zikron-template-changed', templateChanged);
      window.removeEventListener('zikron-card-deleted', deleted);
      window.removeEventListener('zikron-card-updated', updated);
    };
  });
  $effect(() => {
    if (ready)
      writeStored(
        sessionStorage,
        'zikron.review-session',
        session
          ? {
              deckId: session.deck.id,
              cardId: card?.id,
              lastReviewDate: card?.lastReviewDate,
              completedNew: session.completedNew,
              completedDue: session.completedDue,
              progress: session.progress,
              endReason: session.endReason,
              revealed: session.revealed
            }
          : null
      );
  });
</script>

{#snippet sessionCounts(currentSession: Session)}
  {@const completed = currentSession.completedNew + currentSession.completedDue}
  {@const remaining = remainingTotal(currentSession.progress)}
  <div class="session-progress-labels">
    <span><strong>{countText(completed)}</strong> reviewed</span>
    {#if currentSession.endReason === null || remaining !== 0}
      <span><strong>{countText(remaining)}</strong> to go</span>
    {/if}
  </div>
{/snippet}

{#snippet sessionProgress(currentSession: Session)}
  {@const completed = currentSession.completedNew + currentSession.completedDue}
  {@const remaining = remainingTotal(currentSession.progress)}
  {@const total = completed + (remaining ?? 0)}
  {@const percent = total > 0 ? (100 * completed) / total : 0}
  <div class="session-progress" class:progress-endpoint={percent === 0 || percent === 100}>
    {#if remaining !== null}
      <LinearProgress
        {percent}
        aria-label="Review session progress"
        {...{
          'aria-valuemin': 0,
          'aria-valuemax': 100,
          'aria-valuenow': Math.round(percent),
          'aria-valuetext': completed + ' reviewed, ' + remaining + ' to go'
        }}
      />
    {:else}
      <div class="session-progress-unavailable" aria-label="Review progress unavailable"></div>
    {/if}
    {@render sessionCounts(currentSession)}
  </div>
{/snippet}

<svelte:window onpointerdown={outsideMenu} ontouchstart={outsideMenu} onkeydown={keydown} />
{#if view === 'decks'}
  <h1 class="sr-only">Review</h1>
  <div class="page-header review-page-actions">
    <div class="page-actions overview-actions">
      <Button
        variant="outlined"
        iconType="left"
        onclick={() => {
          importOpen = true;
        }}><Icon name="download" size={20} /> Import file</Button
      >
      <Button iconType="left" onclick={() => openDialog('deck')}
        ><Icon name="add" size={20} /> Create deck</Button
      >
    </div>
  </div>
  <div class="review-fab">
    <FAB
      id="review-add-trigger"
      color={deckActionsOpen ? 'primary' : 'primary-container'}
      icon={materialIcon(deckActionsOpen ? 'close' : 'add')}
      aria-label={deckActionsOpen ? 'Close deck actions' : 'Add to collection'}
      aria-expanded={deckActionsOpen}
      aria-controls="mobile-deck-actions"
      onclick={toggleDeckActions}
    />
    <div
      id="mobile-deck-actions"
      class="review-fab-actions"
      role="group"
      aria-label="Deck actions"
      hidden={!deckActionsOpen}
    >
      <Button
        variant="tonal"
        iconType="left"
        onclick={() => {
          closeDeckActions();
          importOpen = true;
        }}
      >
        <Icon name="download" size={20} /> Import file
      </Button>
      <Button
        variant="tonal"
        iconType="left"
        onclick={() => {
          closeDeckActions();
          void openDialog('deck');
        }}
      >
        <Icon name="add" size={20} /> Create deck
      </Button>
    </div>
  </div>
  <section class="deck-panel" aria-label="Decks">
    <div class="deck-table" role="table" aria-label="Your decks">
      <div role="rowgroup">
        <div class="deck-grid deck-table-head" role="row">
          <span role="columnheader" class="deck-column-heading">Deck</span>
          {#each countColumns as column}<span role="columnheader">{column.label}</span>{/each}
          <span role="columnheader" class="blank-heading"><span class="sr-only">Study</span></span>
          <span role="columnheader" class="blank-heading"
            ><span class="sr-only">Custom study</span></span
          >
          <span role="columnheader" class="blank-heading"><span class="sr-only">Options</span></span
          >
        </div>
      </div>
      <div class="deck-table-body" role="rowgroup">
        {#if loading}<p class="empty-state" role="status">Loading decks…</p>
        {:else if loadFailed && !decks.length}
          <div class="empty-state">
            <p>Could not load decks.</p>
            <Button variant="text" iconType="left" onclick={loadDecks}
              ><Icon name="refresh" size={20} /> Try again</Button
            >
          </div>
        {:else if !decks.length}
          <div class="empty-state">
            <h2>Your first deck starts here.</h2>
            <p>Create a deck to start collecting what you want to remember.</p>
            <div class="empty-deck-action">
              <Button variant="text" onclick={() => openDialog('deck')}>Create deck</Button>
            </div>
          </div>
        {:else}
          {#each orderedDecks as deck (deck.id)}
            <div class="deck-grid deck-row" role="row">
              <div class="deck-name" role="cell">
                <span class="deck-icon" aria-hidden="true">
                  {#if deck.icon}
                    {deck.icon}
                  {:else}
                    <Icon name="cards_stack" />
                  {/if}
                </span>
                <span class="deck-title" dir="auto">{deck.name}</span>
              </div>
              {#each countColumns as column}
                <span role="cell" class="deck-count" data-label={column.label}>
                  {dailyCount(counts?.[deck.id], column.key)}
                </span>
              {/each}
              <div class="deck-actions" role="presentation">
                <div role="cell" class="study-action">
                  {#if remainingTotal(counts?.[deck.id] ?? null) === 0}
                    <span class="deck-done"><Icon name="check" size={18} /> All done</span>
                  {:else}
                    <Button variant="tonal" onclick={() => startSession(deck)}>Study now</Button>
                  {/if}
                </div>
                <span role="cell" class="custom-action"
                  ><Button variant="text" disabled title="Custom study is not available yet"
                    >Custom study</Button
                  ></span
                >
              </div>
              <div role="cell" class="deck-menu">
                <Button
                  variant="text"
                  iconType="full"
                  id={'deck-options-' + deck.id}
                  aria-label={deck.name + ' options'}
                  title={deck.name + ' options'}
                  aria-expanded={openMenu === deck.id}
                  onclick={() => toggleMenu(deck.id)}
                >
                  <Icon name="more_vert" />
                </Button>
                {#if openMenu === deck.id}
                  <div
                    id={'deck-menu-' + deck.id}
                    class="context-menu action-menu"
                    class:opens-up={menuAbove}
                    role="group"
                    aria-label={deck.name + ' options'}
                    tabindex="-1"
                  >
                    <Menu>
                      <MenuItem icon={materialIcon('edit')} onclick={() => openDialog('edit', deck)}
                        >Edit deck</MenuItem
                      >
                      <MenuItem
                        icon={materialIcon('settings')}
                        onclick={() => openDialog('options', deck)}>Deck options</MenuItem
                      >
                      <MenuItem icon={materialIcon('file_export')} disabled onclick={() => {}}
                        >Export</MenuItem
                      >
                      <Divider />
                      <div class="danger-menu-item">
                        <MenuItem
                          icon={materialIcon('delete')}
                          onclick={() => openDialog('delete', deck)}>Delete</MenuItem
                        >
                      </div>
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
        <span class="study-deck-icon" aria-hidden="true">
          {#if session.deck.icon}
            {session.deck.icon}
          {:else}
            <Icon name="cards_stack" />
          {/if}
        </span>
        <bdi class="deck-title">{session.deck.name}</bdi>
      </h2>
      {#if session.endReason === null}
        <div class="study-header-actions">
          {#if card}
            <span class="study-phase-badge"
              ><Icon name={cardPhases[card.reviewPhase].icon} size={18} />{cardPhases[
                card.reviewPhase
              ].label}</span
            >
          {/if}
          <div class="study-header-buttons">
            {#if card && !loadingCard && reviewFailure !== 'card'}
              <div class="study-more">
                <Button
                  variant="text"
                  iconType="full"
                  id="study-options-trigger"
                  aria-expanded={studyMenuOpen}
                  aria-label="More review options"
                  title="More review options"
                  onclick={toggleStudyMenu}><Icon name="more_vert" size={22} /></Button
                >
                {#if studyMenuOpen}
                  <div
                    id="study-options-menu"
                    class="context-menu action-menu"
                    role="group"
                    aria-label="Review options"
                    tabindex="-1"
                  >
                    <Menu>
                      <MenuItem
                        icon={materialIcon('edit')}
                        disabled={reviewLocked}
                        onclick={editCurrentCard}>Edit card</MenuItem
                      >
                      <MenuItem icon={materialIcon('archive')} disabled onclick={() => {}}
                        >Bury card</MenuItem
                      >
                      <MenuItem icon={materialIcon('pause_circle')} disabled onclick={() => {}}
                        >Suspend card</MenuItem
                      >
                      <Divider />
                      <MenuItem icon={materialIcon('info')} disabled onclick={() => {}}
                        >Card information</MenuItem
                      >
                    </Menu>
                  </div>
                {/if}
              </div>
            {/if}
            <Button
              variant="text"
              iconType="full"
              id="end-session"
              aria-label="End session"
              title="End session"
              aria-busy={submittingReview}
              disabled={reviewLocked}
              onclick={() => openDialog('end')}><Icon name="close" size={22} /></Button
            >
          </div>
        </div>
      {/if}
    </header>
    {#if session.endReason === null}
      {@render sessionProgress(session)}
    {/if}
    {#if loadingCard}
      <div class="study-empty" role="status"><p>Loading next card…</p></div>
    {:else if reviewFailure === 'card'}
      <div class="study-empty">
        <h2>Could not load the next card.</h2>
        <Button onclick={() => loadNextCard()}>Try again</Button>
      </div>
    {:else if !card}
      {@const remaining = remainingTotal(session.progress)}
      {@const done = remaining === 0}
      <div class="study-empty">
        <Icon name={done ? 'check' : 'calendar_clock'} size={44} />
        <h2>{done ? "You're done with this deck for today." : 'Session finished for now'}</h2>
        {#if !done && remaining !== null}
          <p>Remaining cards are scheduled for later today.</p>
        {/if}
        {@render sessionCounts(session)}
        <Button onclick={backToDecks}>Back to decks</Button>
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
          {#if reviewFailure === 'submission'}
            <Button onclick={retryOrRefresh}
              >{pendingSubmission ? 'Retry review' : 'Refresh card'}</Button
            >
          {:else if !session.revealed}
            <Button onclick={revealAnswer} aria-keyshortcuts="Space">Show answer</Button>
          {:else if reviewFailure === 'intervals'}
            <Button onclick={loadIntervals}>Retry intervals</Button>
          {:else if loadingIntervals || intervals.length !== ratings.length}
            <p role="status" class="muted">Calculating intervals…</p>
          {:else}
            <div
              class="study-ratings"
              role="group"
              aria-label="Rate your answer"
              aria-busy={submittingReview}
            >
              {#each ratings as rating (rating.grade)}
                {@const interval = formatInterval(intervals[rating.grade - 1].interval)}
                <div class="study-rating">
                  <span class="rating-interval">{interval}</span>
                  <Button
                    variant="tonal"
                    style="width: 100%; min-width: 0; padding-inline: 8px;"
                    aria-label={rating.label + ', ' + interval}
                    title={rating.label +
                      ' (' +
                      rating.key +
                      (rating.key === '3' ? ' or Space' : '') +
                      ')'}
                    aria-keyshortcuts={rating.key + (rating.key === '3' ? ' Space' : '')}
                    disabled={!!queuedGrade || pendingSubmission?.input.card.id === card?.id}
                    onclick={() => rateAnswer(rating.key)}>{rating.label}</Button
                  >
                </div>
              {/each}
            </div>
          {/if}
        </div>
      </footer>
    {/if}
  </section>
{/if}

{#if importOpen}
  <CsvImportDialog
    onClose={() => {
      importOpen = false;
    }}
    onImported={loadCounts}
  />
{/if}

<Dialog
  id="review-dialog"
  headline={dialogTitle}
  aria-label={dialogTitle}
  bind:open={dialogOpen}
  closedby="closerequest"
  onclose={() => {
    modal = null;
    ++optionsVersion;
  }}
  oncancel={event => {
    if (saving) event.preventDefault();
  }}
>
  <form
    id="review-form"
    class="form-stack"
    onsubmit={event => {
      event.preventDefault();
      void submit();
    }}
  >
    {#if modal === 'deck' || modal === 'edit'}
      <TextFieldOutlined
        label="Deck name"
        bind:value={name}
        required
        autocomplete="off"
        disabled={saving}
      />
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
            <input
              id="new-cards-per-day"
              type="number"
              min="0"
              max="2147483647"
              step="1"
              bind:value={newCardsPerDay}
              required
              disabled={saving}
            />
          </div>
          <div class="deck-option-row">
            <label for="maximum-reviews-per-day">Maximum reviews per day</label>
            <input
              id="maximum-reviews-per-day"
              type="number"
              min="0"
              max="2147483647"
              step="1"
              bind:value={maximumReviewsPerDay}
              required
              disabled={saving}
            />
          </div>
        </section>
        <section class="deck-options-section" aria-labelledby="scheduling-heading">
          <h2 id="scheduling-heading">Scheduling</h2>
          <div class="deck-option-row">
            <label for="learning-steps">Learning steps</label>
            <input
              id="learning-steps"
              value={options.scheduling.learningSteps.map(delay => delay / 60 + 'm').join(' ')}
              disabled
            />
          </div>
          <div class="deck-option-row">
            <label for="learn-ahead-limit">Learn-ahead limit</label>
            <input
              id="learn-ahead-limit"
              value={options.scheduling.learnAheadLimit / 60 + 'm'}
              disabled
            />
          </div>
          <div class="deck-option-row">
            <label for="desired-retention">Desired retention</label>
            <input
              id="desired-retention"
              value={(options.scheduling.desiredRetention * 100).toLocaleString() + '%'}
              disabled
            />
          </div>
          <div class="deck-option-row">
            <label for="fsrs-parameters">FSRS parameters</label>
            <textarea
              id="fsrs-parameters"
              value={options.scheduling.fsrsParameters.join(', ')}
              rows={6}
              disabled
            ></textarea>
          </div>
        </section>
      {/if}
    {:else if modal === 'end'}
      <p>End the current review session? Your submitted reviews are already saved.</p>
    {:else if modal === 'delete'}
      <p>
        Deleting <strong><bdi>{selectedDeck?.name}</bdi></strong> will permanently remove the deck and all of its cards.
      </p>
    {/if}
    {#if modal === 'deck' || modal === 'edit'}
      <div class="deck-icon-input">
        <TextFieldOutlined
          label="Deck icon (optional)"
          bind:value={deckIcon}
          autocomplete="off"
          disabled={saving}
        />
        <Button
          variant="text"
          onclick={() => {
            deckIcon = '';
          }}
          disabled={saving}>Remove</Button
        >
      </div>
    {/if}
    {#if formError}<p class="form-error" role="alert">{formError}</p>{/if}
  </form>
  {#snippet buttons()}
    <Button
      id="cancel-review-dialog"
      variant="text"
      type="button"
      disabled={saving}
      onclick={closeDialog}>Cancel</Button
    >
    {#if modal === 'end'}
      <Button type="submit" form="review-form">End session</Button>
    {:else if modal === 'delete'}
      <Button
        type="submit"
        form="review-form"
        style="--m3c-primary: var(--m3c-error); --m3c-on-primary: var(--m3c-on-error)"
        disabled={saving}
      >
        {saving ? 'Deleting…' : 'Delete deck'}
      </Button>
    {:else}
      <Button
        type="submit"
        form="review-form"
        disabled={saving || (modal === 'options' && (loadingOptions || !options))}
      >
        {saving ? 'Saving…' : modal === 'deck' ? 'Create deck' : 'Save changes'}
      </Button>
    {/if}
  {/snippet}
</Dialog>
