<script lang="ts">
  import { onMount, tick } from 'svelte';
  import Icon from './Icon.svelte';
  import Emoji from './Emoji.svelte';
  import { request, readStored, type Card, type CardType, type Deck } from '../lib/api';
  import { sanitize, createCard } from '../lib/cardContent';
  let { active = false }: { active?: boolean } = $props();
  type Row = Pick<Card, 'id' | 'sortField' | 'dueDate' | 'dateModified'> & { answer: string };
  type Filter = { kind: 'all' | 'deckId' | 'cardTypeId' | 'tag'; value: string };
  let decks = $state<Deck[]>([]), types = $state<CardType[]>([]), tags = $state<string[]>([]);
  let icons = $state<Record<string,string>>({});
  let filter = $state<Filter>({ kind: 'all', value: '' });
  const batchSize = 50;
  let rows = $state<Row[]>([]), total = $state(0), nextPage = $state(0);
  let loadingMore = $state(false), loadMoreError = $state('');
  const hasMore = $derived(nextPage * batchSize < total);
  let sort = $state('sortField'), direction = $state('asc');
  let selected = $state<Card | null>(null), selectedId = $state('');
  let fields = $state<Record<string,string>>({}), draftTags = $state<string[]>([]);
  let editing = $state(false), busy = $state(false), loading = $state(false), detailLoading = $state(false);
  let notice = $state(''), error = $state('');
  let mobileDetail = $state(false), showFilters = $state(false);
  let modal = $state<'preview' | 'delete' | 'add' | 'tags' | null>(null), revealed = $state(false);
  let addDeck = $state('1'), addType = $state('1'), addFields = $state<Record<string,string>>({});
  let addTags = $state(''), newTag = $state('');
  let dialog: HTMLDialogElement;
  let cancelDelete = $state<HTMLButtonElement>();
  let listVersion = 0, detailVersion = 0;
  let listController: AbortController | undefined, detailController: AbortController | undefined;
  let listScroll = $state<HTMLDivElement>();
  const definitions = $derived(types.find(type => type.id === selected?.cardTypeId)?.fieldDefinitions ?? []);
  const addDefinitions = $derived(types.find(type => type.id === addType)?.fieldDefinitions ?? []);
  const dirty = $derived(!!selected && JSON.stringify(fields) !== JSON.stringify(selected.fields));
  function message(e: unknown) { return e instanceof Error ? e.message : 'Request failed.'; }
  function date(value: number | null) { return value === null ? 'New' : new Date(value * 1000).toLocaleString(); }
  function canLeave() {
    if (busy || dirty) { notice = 'Save or cancel your changes before selecting another card or filter.'; return false; }
    return true;
  }
  async function choices() {
    [decks, types, tags] = await Promise.all([request<Deck[]>('/api/decks'),
      request<CardType[]>('/api/card-types'), request<string[]>('/api/tags')]);
    icons = readStored(localStorage, 'zikron.deck-icons', {});
  }
  async function select(id: string, openMobile = true, internal = false) {
    if (!internal && (loading || !canLeave())) return;
    selectedId = id; selected = null; editing = false;
    mobileDetail = openMobile; detailLoading = true;
    const version = ++detailVersion;
    detailController?.abort(); detailController = new AbortController();
    try {
      const card = await request<Card>('/api/cards/' + id, undefined, 'GET', detailController.signal);
      if (version !== detailVersion) return;
      selected = card; fields = { ...card.fields }; draftTags = [...card.tags];
    } catch(e) { if (version === detailVersion && !detailController?.signal.aborted) error = message(e); }
    finally { if (version === detailVersion) detailLoading = false; }
  }
  function fetchRows(page: number, signal?: AbortSignal) {
    const query = new URLSearchParams({ page: String(page), sort, direction });
    if (filter.kind !== 'all') query.set(filter.kind, filter.value);
    return request<{items:Row[];total:number}>('/api/cards?' + query, undefined, 'GET', signal);
  }
  async function load(prefer = '', nearest = 0, preserveEditor = false, reset = false) {
    const version = ++listVersion;
    listController?.abort(); listController = new AbortController();
    const signal = listController.signal;
    ++detailVersion; detailController?.abort(); detailLoading = false;
    const targetCount = reset ? batchSize : Math.max(batchSize, nextPage * batchSize, nearest + 1);
    const scrollTop = reset ? 0 : listScroll?.scrollTop ?? 0;
    loading = true; loadingMore = false; loadMoreError = ''; error = '';
    try {
      const refreshed: Row[] = [];
      let loadedPages = 0, matchCount = 0, found = !prefer;
      while (true) {
        const result = await fetchRows(loadedPages, signal);
        if (version !== listVersion) return;
        refreshed.push(...result.items); matchCount = result.total; loadedPages++;
        found ||= result.items.some(row => row.id === prefer);
        if (!result.items.length || loadedPages * batchSize >= matchCount
          || (loadedPages * batchSize >= targetCount && found)) break;
      }
      rows = refreshed; total = matchCount; nextPage = loadedPages;
      const id = rows.find(row => row.id === prefer)?.id ?? rows[Math.min(nearest, rows.length - 1)]?.id;
      if (!preserveEditor) {
        selected = null; selectedId = ''; editing = false;
        if (id) await select(id, mobileDetail, true);
      }
      await tick();
      if (version === listVersion && listScroll) listScroll.scrollTop = scrollTop;
    } catch(e) { if (version === listVersion && !signal.aborted) error = message(e); }
    finally { if (version === listVersion) loading = false; }
  }
  async function loadMore() {
    if (!active || loading || loadingMore || busy || !hasMore) return;
    const version = listVersion, signal = listController?.signal;
    loadingMore = true; loadMoreError = '';
    try {
      const result = await fetchRows(nextPage, signal);
      if (version !== listVersion) return;
      const existing = new Set(rows.map(row => row.id));
      rows = [...rows, ...result.items.filter(row => !existing.has(row.id))];
      total = result.total;
      nextPage = result.items.length ? nextPage + 1 : Math.ceil(total / batchSize);
    } catch(e) {
      if (version === listVersion && !signal?.aborted) loadMoreError = message(e);
    } finally {
      if (version === listVersion) loadingMore = false;
    }
  }
  function checkLoadMore() {
    if (!loadMoreError && listScroll && listScroll.clientHeight > 0
      && listScroll.scrollHeight - listScroll.scrollTop - listScroll.clientHeight < 200) void loadMore();
  }
  async function revealSelected() {
    await tick();
    listScroll?.querySelector<HTMLTableRowElement>('tr[aria-selected="true"]')?.scrollIntoView({block:'nearest'});
  }
  async function setFilter(kind: Filter['kind'], value = '') {
    if (!canLeave()) return;
    filter = { kind, value }; mobileDetail = false; showFilters = false; await load('', 0, false, true);
  }
  async function sortBy(column: string) {
    if (!canLeave()) return;
    direction = sort === column && direction === 'asc' ? 'desc' : 'asc'; sort = column; await load('', 0, false, true);
  }
  function cancel() {
    if (!selected || busy) return;
    fields = { ...selected.fields }; draftTags = [...selected.tags]; editing = false; notice = '';
  }
  async function save() {
    if (!selected || busy) return;
    busy = true; error = '';
    try {
      const card = await request<Card>('/api/cards/' + selected.id, { fields, tags: selected.tags }, 'PUT');
      selected = card; fields = {...card.fields}; draftTags = [...card.tags]; editing = false;
      window.dispatchEvent(new CustomEvent('zikron-card-updated', { detail: card }));
      await choices(); await load(card.id, 0, true); await revealSelected(); notice = 'Card saved.';
    } catch(e) { error = message(e); }
    finally { busy = false; }
  }
  function addTag() {
    const tag = newTag.trim();
    if (tag && !draftTags.includes(tag)) draftTags = [...draftTags, tag];
    newTag = '';
  }
  async function saveTags() {
    if (!selected || busy) return;
    addTag();
    busy = true;
    error = '';
    try {
      const current = await request<Card>('/api/cards/' + selected.id);
      const card = await request<Card>('/api/cards/' + selected.id,
        { fields: current.fields, tags: draftTags }, 'PUT');
      selected = { ...selected, tags: card.tags, dateModified: card.dateModified };
      window.dispatchEvent(new CustomEvent('zikron-card-updated', { detail: card }));
      dialog.close();
      modal = null;
      await choices();
      await load(card.id, 0, true);
      notice = 'Tags saved.';
    } catch(e) {
      error = message(e);
    } finally {
      busy = false;
    }
  }
  async function open(kind: typeof modal) {
    if (kind === 'add' && !canLeave()) return;
    if (kind === 'delete' && !canLeave()) return;
    error = ''; modal = kind; revealed = false;
    if (kind === 'add') {
      addDeck = filter.kind === 'deckId' ? filter.value : decks.find(deck => deck.id === '1')?.id ?? decks[0]?.id ?? '';
      addType = filter.kind === 'cardTypeId' ? filter.value : types.find(type => type.id === '1')?.id ?? types[0]?.id ?? '';
      addFields = {}; addTags = '';
    }
    if (kind === 'tags' && selected) {
      draftTags = [...selected.tags];
      newTag = '';
    }
    await tick(); dialog.showModal();
    if (kind === 'tags') document.getElementById('new-tag')?.focus();
    if (kind === 'delete') cancelDelete?.focus();
  }
  async function remove() {
    if (!selected || busy) return;
    busy = true;
    const id = selected.id, index = rows.findIndex(row => row.id === id);
    try {
      await request<void>('/api/cards/' + id, undefined, 'DELETE');
      window.dispatchEvent(new CustomEvent('zikron-card-deleted', { detail: id }));
      dialog.close(); modal = null;
      await choices(); await load('', Math.max(0, index)); notice = 'Card deleted.';
    } catch(e) { error = message(e); } finally { busy = false; }
  }
  async function add() {
    busy = true; error = '';
    try {
      const card = await createCard(addDeck, addType, addFields, addTags.split(',').map(x => x.trim()).filter(Boolean));
      window.dispatchEvent(new CustomEvent('zikron-card-added', { detail: card }));
      dialog.close(); modal = null;
      const matches = filter.kind === 'all' || (filter.kind === 'deckId' && filter.value === card.deckId)
        || (filter.kind === 'cardTypeId' && filter.value === card.cardTypeId)
        || (filter.kind === 'tag' && card.tags.includes(filter.value));
      if (!matches) filter = {kind:'all', value:''};
      await choices(); await load(card.id); await revealSelected(); mobileDetail = true; notice = 'Card added.';
    } catch(e) { error = message(e); } finally { busy = false; }
  }
  async function rowKey(event: KeyboardEvent, index: number) {
    if (!['ArrowDown','ArrowUp','Home','End'].includes(event.key)) return;
    event.preventDefault();
    if (!canLeave() || loading) return;
    const version = listVersion;
    if (event.key === 'ArrowDown' && index === rows.length - 1 && hasMore) await loadMore();
    if (version !== listVersion || !rows.length) return;
    const next = event.key === 'Home' ? 0 : event.key === 'End' ? rows.length - 1
      : Math.max(0, Math.min(rows.length - 1, index + (event.key === 'ArrowDown' ? 1 : -1)));
    void select(rows[next].id, false);
    await tick();
    listScroll?.querySelectorAll<HTMLTableRowElement>('tbody tr')[next]?.focus();
  }
  onMount(() => {
    const deleted = (event: Event) => {
      const id = (event as CustomEvent<string>).detail;
      decks = decks.filter(deck => deck.id !== id);
      delete icons[id];
      ++listVersion; listController?.abort();
      ++detailVersion; detailController?.abort();
      loading = false; loadingMore = false; detailLoading = false; loadMoreError = '';

      if (filter.kind === 'deckId' && filter.value === id) {
        filter = { kind: 'all', value: '' };
        rows = []; total = 0; nextPage = 0;
      }
      if (selected?.deckId === id || !selected) {
        selected = null; selectedId = ''; editing = false;
        fields = {}; draftTags = []; notice = '';
        mobileDetail = false;
      }
    };
    window.addEventListener('zikron-deck-deleted', deleted);
    return () => window.removeEventListener('zikron-deck-deleted', deleted);
  });

  $effect(() => {
    if (active && !loading && !loadingMore && !busy && !loadMoreError && rows.length && hasMore
      && (!mobileDetail || listScroll?.clientHeight) && !showFilters && listScroll) void tick().then(checkLoadMore);
  });
  $effect(() => {
    if (active) {
      void choices().then(() => { if (!busy) void load(selectedId, 0, dirty); }).catch(e => error = message(e));
    }
  });
</script>

<svelte:window onresize={checkLoadMore} />
<div class="page-header browse-header"><h1>Browse</h1>
  <div class="page-actions">
    <button class="text-button mobile-filters" onclick={() => showFilters = !showFilters}><Icon name="manage_search" size={20}/>FILTERS</button>
    <button class="primary-button" onclick={() => open('add')} disabled={busy || !decks.length || !types.length}>ADD CARD</button>
  </div>
</div>
{#if notice}<p class="browse-notice" role="status">{notice}</p>{/if}
{#if error}<p class="form-error" role="alert">{error} <button class="text-button" onclick={() => { if (!dirty) void load(selectedId); }}>RETRY</button></p>{/if}
<div class="browse-layout" class:mobile-detail={mobileDetail}>
  <aside class="browse-filters" class:filters-open={showFilters} aria-label="Card filters">
    <label class="browse-search"><Icon name="search" size={20}/><input disabled placeholder="Search cards" aria-label="Search cards (coming later)" /></label>
    <button class:chosen={filter.kind === 'all'} onclick={() => setFilter('all')}><Icon name="cards_stack" size={19}/>All Cards</button>
    {#each [{title:'Decks',kind:'deckId',icon:'cards_stack'}, {title:'Card Types',kind:'cardTypeId',icon:'library_books'}, {title:'Tags',kind:'tag',icon:'sell'}] as group}
      <details open><summary><Icon name={group.icon} size={19}/>{group.title}<span class="filter-expand"><Icon name="expand_more" size={24}/></span></summary>
        {#each (group.kind === 'deckId' ? decks : group.kind === 'cardTypeId' ? types : tags.map(tag => ({id:tag,name:tag}))) as item (item.id)}
          <button class="filter-item" class:chosen={filter.kind === group.kind && filter.value === item.id}
            onclick={() => setFilter(group.kind as Filter['kind'],item.id)}>
            {#if group.kind === 'deckId'}{#if icons[item.id]}<Emoji value={icons[item.id]}/>{:else}<Icon name="cards_stack" size={16}/>{/if}{/if}
            <bdi>{item.name || '(empty tag)'}</bdi>
          </button>
        {/each}
      </details>
    {/each}
  </aside>
  <div class="browse-main">
    <section class="browse-list" aria-label="Cards">
      <div class="browse-table-scroll" bind:this={listScroll} onscroll={checkLoadMore}>
        <table aria-label="Card list" aria-busy={loading}>
          <thead><tr>{#each [{label:'Sort Field',key:'sortField'}, {label:'Answer',key:''}, {label:'Due date',key:'dueDate'}, {label:'Date modified',key:'dateModified'}] as col}
            <th aria-sort={sort === col.key ? direction === 'asc' ? 'ascending' : 'descending' : undefined}>
              {#if col.key}<button onclick={() => sortBy(col.key)}>{col.label}{#if sort === col.key}<Icon name={direction === 'asc' ? 'arrow_upward' : 'arrow_downward'} size={20}/>{/if}</button>{:else}{col.label}{/if}
            </th>{/each}</tr></thead>
          <tbody>{#each rows as row,index (row.id)}
            <tr tabindex={selectedId === row.id ? 0 : -1} aria-selected={selectedId === row.id}
              class:selected={selectedId === row.id} onclick={() => select(row.id)} onkeydown={e => rowKey(e,index)}>
              <td><bdi>{row.sortField || '—'}</bdi></td><td><bdi>{row.answer || '—'}</bdi></td>
              <td>{date(row.dueDate)}</td><td>{date(row.dateModified)}</td>
            </tr>
          {/each}</tbody>
        </table>
        {#if !rows.length}<p class="browse-empty">{loading ? 'Loading cards…' : 'No cards match this filter.'}</p>{/if}
        <div class="browse-list-status" role="status">
          {#if loadingMore}Loading more cards…
          {:else if loadMoreError}<span>{loadMoreError}</span><button class="text-button" onclick={loadMore}>RETRY</button>
          {:else if rows.length}{total} {total === 1 ? 'card' : 'cards'}{/if}
        </div>
      </div>
    </section>
    <section class="browse-editor" aria-label="Card fields" aria-busy={detailLoading}>
      <header class="browse-toolbar">
        <button class="icon-button mobile-back" aria-label="Back to card list" title="Back to card list" onclick={() => {mobileDetail=false;}}><Icon name="arrow_back"/></button>
        <span class="muted">{selected ? types.find(t => t.id === selected.cardTypeId)?.name : detailLoading ? 'Loading…' : 'Select a card'}</span>
        <div class="browse-tools">
          <button class="text-button browse-cancel" class:inactive={!editing} disabled={busy || !editing}
            tabindex={editing ? 0 : -1} onclick={cancel}>CANCEL</button>
          <button class="icon-button" title="Preview card" aria-label="Preview card" disabled={!selected || busy} onclick={() => open('preview')}><Icon name="visibility" size={20}/></button>
          <button class="icon-button" title={editing ? 'Save card' : 'Edit card'} aria-label={editing ? 'Save card' : 'Edit card'} disabled={!selected || busy} onclick={() => {if(editing)void save();else editing=true;}}><Icon name={editing ? 'save' : 'edit'} size={20}/></button>
          <button class="icon-button" title="Edit tags" aria-label="Edit tags" disabled={!selected || busy} onclick={() => open('tags')}><Icon name="sell" size={20}/></button>
          <button class="icon-button danger-action" title="Delete card" aria-label="Delete card" disabled={!selected || busy} onclick={() => open('delete')}><Icon name="delete" size={20}/></button>
        </div>
      </header>
      <div class="browse-fields">
        {#if selected}
          {#each definitions as field (field.id)}
            <div class="browse-field"><label for={'edit-'+field.id}>{field.name}</label>
              <div class="browse-field-box" class:editing>
                <div class="browse-field-content" dir="auto">{@html sanitize(selected.fields[field.id] ?? '')}</div>
                <textarea class="browse-field-source" id={'edit-'+field.id} dir="auto"
                  readonly={!editing} disabled={busy} tabindex={editing ? 0 : -1}
                  value={fields[field.id] ?? ''} oninput={e => fields[field.id]=e.currentTarget.value} rows="3"></textarea>
              </div>
            </div>
          {/each}
        {/if}
      </div>
    </section>
  </div>
</div>
<dialog class="app-dialog browse-dialog" class:preview-dialog={modal === 'preview'} bind:this={dialog} oncancel={e => {if(busy)e.preventDefault();}} onclose={() => modal=null}>
  <header class="dialog-header"><h2>{modal === 'delete' ? 'Delete card?' : modal === 'add' ? 'Add card' : modal === 'tags' ? 'Edit tags' : 'Preview'}</h2><button class="icon-button" aria-label="Close" disabled={busy} onclick={() => dialog.close()}><Icon name="close"/></button></header>
  <div class="browse-dialog-body">
    {#if modal === 'delete'}<p>Delete “{selected?.sortField || 'Untitled card'}”? This permanently removes the card.</p>
      <footer class="dialog-actions"><button bind:this={cancelDelete} class="text-button" disabled={busy} onclick={() => dialog.close()}>CANCEL</button><button class="primary-button danger-button" disabled={busy} onclick={remove}>DELETE</button></footer>
    {:else if modal === 'tags' && selected}
      <form onsubmit={e => { e.preventDefault(); void saveTags(); }}>
        <div class="tag-input-row">
          <input id="new-tag" aria-label="Tag name" placeholder="Tag name" bind:value={newTag} disabled={busy}/>
          <button type="button" class="text-button" disabled={busy || !newTag.trim()} onclick={addTag}>ADD</button>
        </div>
        <div class="browse-tags">
          {#each draftTags as tag}
            <span class="browse-tag">
              <span dir="auto">{tag || '(empty tag)'}</span>
              <button type="button" class="icon-button" onclick={() => draftTags=draftTags.filter(value => value !== tag)}
                disabled={busy} aria-label={'Remove tag ' + tag} title={'Remove tag ' + tag}>
                <Icon name="close" size={20}/>
              </button>
            </span>
          {/each}
        </div>
        <footer class="dialog-actions">
          <button type="button" class="text-button" disabled={busy} onclick={() => dialog.close()}>CANCEL</button>
          <button type="submit" class="primary-button" disabled={busy}>SAVE</button>
        </footer>
      </form>
    {:else if modal === 'preview' && selected}
      {#each definitions as field,index}
        <div class="card-field" class:answer={index > 0} class:preview-concealed={index > 0 && !revealed}>
          <div class="card-html" dir="auto">{@html sanitize(fields[field.id] ?? '')}</div>
        </div>
      {/each}
      <button class="primary-button" class:preview-concealed={revealed} disabled={revealed}
        onclick={() => revealed=true}>SHOW ANSWER</button>
    {:else if modal === 'add'}
      <form onsubmit={e => {e.preventDefault();void add();}}>
        <label for="add-deck">Deck</label><select id="add-deck" bind:value={addDeck} disabled={busy}>{#each decks as deck}<option value={deck.id}>{deck.name}</option>{/each}</select>
        <label for="add-type">Card type</label><select id="add-type" bind:value={addType} disabled={busy} onchange={() => addFields={}}>{#each types as type}<option value={type.id}>{type.name}</option>{/each}</select>
        {#each addDefinitions as field}<label for={'add-'+field.id}>{field.name}</label><textarea id={'add-'+field.id} dir="auto" value={addFields[field.id] ?? ''} oninput={e => addFields[field.id]=e.currentTarget.value} disabled={busy} rows="3"></textarea>{/each}
        <label for="add-tags">Tags (comma-separated)</label><input id="add-tags" bind:value={addTags} disabled={busy}/>
        <footer class="dialog-actions"><button type="button" class="text-button" disabled={busy} onclick={() => dialog.close()}>CANCEL</button><button class="primary-button" disabled={busy || !addDeck || !addType}>ADD CARD</button></footer>
      </form>
    {/if}
    {#if error}<p class="form-error" role="alert">{error}</p>{/if}
  </div>
</dialog>
