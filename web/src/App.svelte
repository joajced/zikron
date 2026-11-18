<script lang="ts">
  import { onMount } from 'svelte';

  type Deck = { id: string | null; name: string };
  type Action = 'lookup' | 'deck' | 'card';
  type Feedback = { action: Action; message: string; error: boolean };

  let activeDeck = $state<Deck | null>(null);
  let lookupId = $state('1');
  let deckName = $state('');
  let cardTypeId = $state('1');
  let pending = $state<Action | null>(null);
  let feedback = $state<Feedback | null>(null);

  function parseId(value: string): string {
    const text = value.trim();
    if (!/^\d{1,19}$/.test(text)) {
      throw new Error('Enter a positive whole number.');
    }
    const id = BigInt(text);
    if (id <= 0n || id > 9223372036854775807n) {
      throw new Error('Enter a valid positive ID.');
    }
    return id.toString();
  }

  async function request<T>(path: string, body?: string): Promise<T> {
    const response = await fetch(path, body === undefined ? undefined : {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body
    });
    const text = await response.text();

    if (!response.ok) {
      try {
        const error = JSON.parse(text)?.error;
        if (typeof error === 'string') {
          throw new Error(error);
        }
      } catch (error) {
        if (!(error instanceof SyntaxError)) throw error;
      }
      throw new Error(`Request failed (${response.status}).`);
    }

    // Keep integer deck IDs exact even when they exceed JavaScript's safe range.
    return JSON.parse(text, (key: string, value: unknown, context?: { source?: string }) => {
      if (key === 'id' && typeof value === 'number') {
        return context?.source ?? (Number.isSafeInteger(value) ? String(value) : null);
      }
      return value;
    }) as T;
  }

  async function run(action: Action, work: () => Promise<string | void>) {
    if (pending) return;
    pending = action;
    feedback = null;
    try {
      const message = await work();
      if (message) feedback = { action, message, error: false };
    } catch (error) {
      const message = error instanceof Error ? error.message : 'Something went wrong.';
      feedback = { action, message, error: true };
    } finally {
      pending = null;
    }
  }

  function findDeck() {
    return run('lookup', async () => {
      const id = parseId(lookupId);
      const deck = await request<Deck>(`/api/decks/${id}`);
      activeDeck = { ...deck, id };
    });
  }

  function createDeck() {
    return run('deck', async () => {
      const name = deckName.trim();
      if (!name) throw new Error('Enter a deck name.');

      const deck = await request<Deck>('/api/decks', JSON.stringify({ name }));
      activeDeck = deck;
      lookupId = deck.id ?? '';
      deckName = '';
      return deck.id ? 'Deck created.' : 'Deck created. Find it by ID before adding a card.';
    });
  }

  function createCard() {
    return run('card', async () => {
      if (!activeDeck?.id) return;
      const deckId = parseId(activeDeck.id);
      const typeId = parseId(cardTypeId);
      await request('/api/cards', `{"deckId":${deckId},"cardTypeId":${typeId}}`);
      return 'Card created.';
    });
  }

  onMount(() => { void findDeck(); });
</script>

<main>
  <h1>Zikron</h1>

  <section class="current-deck" aria-labelledby="current-deck-title">
    <div class="deck-details">
      <h2 id="current-deck-title">Current deck</h2>
      <p class="deck-name" aria-live="polite">
        {activeDeck?.name ?? (pending === 'lookup' ? 'Loading…' : 'No deck selected')}
      </p>
    </div>
    <div class="card-action">
      <label for="card-type-id">Card type ID</label>
      <input id="card-type-id" bind:value={cardTypeId} inputmode="numeric" required />
      <button type="button" onclick={createCard} disabled={pending !== null || !activeDeck?.id}>
        {pending === 'card' ? 'Creating…' : 'Create card'}
      </button>
      {#if feedback?.action === 'card'}
        <p class:error={feedback.error} class="feedback" role="status">{feedback.message}</p>
      {/if}
    </div>
  </section>

  <div class="deck-actions">
    <section aria-labelledby="lookup-title">
      <h2 id="lookup-title">Find a deck</h2>
      <form onsubmit={(event) => { event.preventDefault(); void findDeck(); }}>
        <label for="deck-id">Deck ID</label>
        <div class="form-row">
          <input id="deck-id" bind:value={lookupId} inputmode="numeric" required />
          <button type="submit" disabled={pending !== null}>
            {pending === 'lookup' ? 'Loading…' : 'Find deck'}
          </button>
        </div>
      </form>
      {#if feedback?.action === 'lookup'}
        <p class:error={feedback.error} class="feedback" role="status">{feedback.message}</p>
      {/if}
    </section>

    <section aria-labelledby="create-title">
      <h2 id="create-title">New deck</h2>
      <form onsubmit={(event) => { event.preventDefault(); void createDeck(); }}>
        <label for="deck-name">Deck name</label>
        <div class="form-row">
          <input id="deck-name" bind:value={deckName} required />
          <button type="submit" disabled={pending !== null}>
            {pending === 'deck' ? 'Creating…' : 'Create deck'}
          </button>
        </div>
      </form>
      {#if feedback?.action === 'deck'}
        <p class:error={feedback.error} class="feedback" role="status">{feedback.message}</p>
      {/if}
    </section>
  </div>
</main>
