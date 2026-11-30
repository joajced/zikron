<script lang="ts">
  import { onMount, tick, untrack } from 'svelte';
  import { Button, Checkbox, Chip, Dialog, ListItem, SelectOutlined, TextFieldOutlined, TextFieldOutlinedMultiline, snackbar } from 'm3-svelte';
  import { SvelteSet } from 'svelte/reactivity';
  import { materialIcon } from '../lib/materialIcons';
  import Icon from './Icon.svelte';
  import Emoji from './Emoji.svelte';
  import { request, type Card, type CardType, type Deck } from '../lib/api';
  import { sanitize, createCard, cardPresentation } from '../lib/cardContent';
  let { active = false }: { active?: boolean } = $props();
  type Row = Pick<Card, 'id' | 'sortField' | 'dueDate' | 'dateModified'> & { answer: string };
  type Filter = { kind: 'all' | 'deckId' | 'cardTypeId' | 'tag' | 'untagged' | 'reviewPhase'; value: string };
  let decks = $state<Deck[]>([]), types = $state<CardType[]>([]), tags = $state<string[]>([]);
  const phases = [
    { id: '0', name: 'New', icon: 'fiber_new' }, { id: '1', name: 'Learning', icon: 'school' },
    { id: '2', name: 'Review', icon: 'calendar_clock' }
  ];
  let filter = $state<Filter>({ kind: 'all', value: '' });
  const batchSize = 50;
  let rows = $state<Row[]>([]), total = $state(0), nextPage = $state(0);
  let loadingMore = $state(false), loadMoreFailed = $state(false);
  const hasMore = $derived(nextPage * batchSize < total);
  let sort = $state('sortField'), direction = $state('asc');
  let selected = $state<Card | null>(null), selectedId = $state('');
  let fields = $state<Record<string,string>>({}), draftTags = $state<string[]>([]);
  let editing = $state(false), busy = $state(false), loading = $state(false), detailLoading = $state(false);
  let error = $state('');
  let listFailed = $state(false), detailFailed = $state(false);
  const checked = new SvelteSet<string>();
  const allChecked = $derived(rows.length > 0 && rows.every(row => checked.has(row.id)));
  const someChecked = $derived(rows.some(row => checked.has(row.id)));
  function checkRow(id: string, value: boolean) { if (value) checked.add(id); else checked.delete(id); }
  function checkLoaded(value: boolean) { for (const row of rows) checkRow(row.id, value); }
  let mobileDetail = $state(false), showFilters = $state(false);
  let modal = $state<'preview' | 'delete' | 'add' | null>(null), revealed = $state(false);
  let addDeck = $state('1'), addType = $state('1'), addFields = $state<Record<string,string>>({});
  let addTags = $state(''), newTag = $state('');
  let dialogOpen = $state(false);
  const dialogTitle = $derived(modal === 'delete' ? 'Delete card?' : modal === 'add' ? 'Add card' : 'Preview');
  let listVersion = 0, detailVersion = 0;
  let listController: AbortController | undefined, detailController: AbortController | undefined;
  let listScroll = $state<HTMLDivElement>();
  const definitions = $derived(types.find(type => type.id === selected?.cardTypeId)?.fieldDefinitions ?? []);
  const addDefinitions = $derived(types.find(type => type.id === addType)?.fieldDefinitions ?? []);
  const dirty = $derived(!!selected && (
    JSON.stringify(fields) !== JSON.stringify(selected.fields)
    || JSON.stringify(draftTags) !== JSON.stringify(selected.tags)
    || !!newTag.trim()
  ));
  function message(e: unknown) { return e instanceof Error ? e.message : 'Request failed.'; }
  function notifyError(e: unknown, retry?: () => void) {
    if (active) snackbar(message(e), retry ? { Retry: retry } : undefined, true, 8000);
  }
  function retryList() { if (!busy) void refreshBrowse(selectedId, 0, dirty); }
  async function refreshBrowse(prefer = selectedId, nearest = 0, preserveEditor = dirty) {
    loading = true; listFailed = false;
    try {
      await choices();
      await load(prefer, nearest, preserveEditor);
    } catch (e) {
      listFailed = true;
      notifyError(e, retryList);
      loading = false;
    }
  }
  function date(value: number | null) { return value === null ? 'New' : new Date(value * 1000).toLocaleString(undefined, { dateStyle: 'short', timeStyle: 'short' }); }
  function canLeave() {
    if (busy || dirty) { snackbar('Save or cancel your changes before selecting another card or filter.'); return false; }
    return true;
  }
  async function choices() {
    [decks, types, tags] = await Promise.all([request<Deck[]>('/api/decks?includeEmptyDefault=false'),
      request<CardType[]>('/api/card-types'), request<string[]>('/api/tags')]);
    if (filter.kind === 'deckId' && !decks.some(deck => deck.id === filter.value)) {
      filter = { kind: 'all', value: '' };
      checked.clear();
    }
  }
  async function select(id: string, openMobile = true, internal = false) {
    if (!internal && (loading || !canLeave())) return;
    selectedId = id; selected = null; editing = false; newTag = '';
    mobileDetail = openMobile; detailLoading = true; detailFailed = false;
    const version = ++detailVersion;
    detailController?.abort(); detailController = new AbortController();
    try {
      const card = await request<Card>('/api/cards/' + id, undefined, 'GET', detailController.signal);
      if (version !== detailVersion) return;
      selected = card; fields = { ...card.fields }; draftTags = [...card.tags];
    } catch(e) {
      if (version === detailVersion && !detailController?.signal.aborted) {
        detailFailed = true;
        notifyError(e, () => { if (selectedId === id) void select(id, openMobile); });
      }
    }
    finally { if (version === detailVersion) detailLoading = false; }
  }
  function fetchRows(page: number, signal?: AbortSignal) {
    const query = new URLSearchParams({ page: String(page), sort, direction });
    if (filter.kind === 'untagged') query.set('untagged', 'true');
    else if (filter.kind !== 'all') query.set(filter.kind, filter.value);
    return request<{items:Row[];total:number}>('/api/cards?' + query, undefined, 'GET', signal);
  }
  async function load(prefer = '', nearest = 0, preserveEditor = false, reset = false) {
    const version = ++listVersion;
    listController?.abort(); listController = new AbortController();
    const signal = listController.signal;
    ++detailVersion; detailController?.abort(); detailLoading = false;
    const targetCount = reset ? batchSize : Math.max(batchSize, nextPage * batchSize, nearest + 1);
    const scrollTop = reset ? 0 : listScroll?.scrollTop ?? 0;
    loading = true; loadingMore = false; loadMoreFailed = false; listFailed = false;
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
      rows = refreshed;
      const loadedIds = new Set(rows.map(row => row.id));
      for (const id of checked) if (!loadedIds.has(id)) checked.delete(id);
      total = matchCount; nextPage = loadedPages;
      const id = rows.find(row => row.id === prefer)?.id ?? rows[Math.min(nearest, rows.length - 1)]?.id;
      if (!preserveEditor) {
        selected = null; selectedId = ''; editing = false; detailFailed = false; newTag = '';
        if (id) await select(id, mobileDetail, true);
      }
      await tick();
      if (version === listVersion && listScroll) listScroll.scrollTop = scrollTop;
    } catch(e) {
      if (version === listVersion && !signal.aborted) {
        listFailed = true;
        notifyError(e, retryList);
      }
    }
    finally { if (version === listVersion) loading = false; }
  }
  async function loadMore() {
    if (!active || loading || loadingMore || busy || listFailed || !hasMore) return;
    const version = listVersion, signal = listController?.signal;
    loadingMore = true; loadMoreFailed = false;
    try {
      const result = await fetchRows(nextPage, signal);
      if (version !== listVersion) return;
      const existing = new Set(rows.map(row => row.id));
      rows = [...rows, ...result.items.filter(row => !existing.has(row.id))];
      total = result.total;
      nextPage = result.items.length ? nextPage + 1 : Math.ceil(total / batchSize);
    } catch(e) {
      if (version === listVersion && !signal?.aborted) {
        loadMoreFailed = true;
        notifyError(e, () => void loadMore());
      }
    } finally {
      if (version === listVersion) loadingMore = false;
    }
  }
  function checkLoadMore() {
    if (!listFailed && !loadMoreFailed && listScroll && listScroll.clientHeight > 0
      && listScroll.scrollHeight - listScroll.scrollTop - listScroll.clientHeight < 200) void loadMore();
  }
  async function revealSelected() {
    await tick();
    listScroll?.querySelector<HTMLTableRowElement>('tr[data-current="true"]')?.scrollIntoView({block:'nearest'});
  }
  async function setFilter(kind: Filter['kind'], value = '') {
    if (!canLeave()) return;
    checked.clear(); filter = { kind, value }; mobileDetail = false; showFilters = false; await load('', 0, false, true);
  }
  function matchesFilter(card: Card) {
    switch (filter.kind) {
      case 'all': return true;
      case 'deckId': return card.deckId === filter.value;
      case 'cardTypeId': return card.cardTypeId === filter.value;
      case 'tag': return card.tags.includes(filter.value);
      case 'untagged': return card.tags.length === 0;
      case 'reviewPhase': return filter.value === '1'
        ? card.reviewPhase === 1 || card.reviewPhase === 3
        : String(card.reviewPhase) === filter.value;
    }
  }
  async function sortBy(column: string) {
    if (!canLeave()) return;
    direction = sort === column && direction === 'asc' ? 'desc' : 'asc'; sort = column; await load('', 0, false, true);
  }
  function cancel() {
    if (!selected || busy) return;
    fields = { ...selected.fields }; draftTags = [...selected.tags]; newTag = ''; editing = false; error = '';
  }
  async function save() {
    if (!selected || busy || !editing) return;
    addTag();
    busy = true; error = '';
    try {
      const card = await request<Card>('/api/cards/' + selected.id, { fields, tags: draftTags }, 'PUT');
      selected = card; fields = {...card.fields}; draftTags = [...card.tags]; editing = false;
      window.dispatchEvent(new CustomEvent('zikron-card-updated', { detail: card }));
      if (!matchesFilter(card)) {
        checked.clear(); filter = {kind:'all', value:''};
      }
      snackbar('Card saved.', undefined, true);
      await refreshBrowse(card.id, 0, true); await revealSelected();
    } catch(e) { notifyError(e); }
    finally { busy = false; }
  }
  function addTag() {
    if (!editing || busy) return;
    const tag = newTag.trim();
    if (tag && !draftTags.includes(tag)) draftTags = [...draftTags, tag];
    newTag = '';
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
    dialogOpen = true;
    await tick();
    if (kind === 'delete') document.getElementById('cancel-card-delete')?.focus();
    if (kind === 'preview') document.getElementById('preview-action')?.focus();
  }
  function advancePreview() {
    if (revealed) dialogOpen = false;
    else revealed = true;
  }
  function previewKey(event: KeyboardEvent) {
    if (!active || !dialogOpen || modal !== 'preview' || event.code !== 'Space'
      || event.repeat || event.ctrlKey || event.altKey || event.metaKey
      || (event.target instanceof Element && event.target.closest('button, a, input, textarea, select, [contenteditable]'))) return;
    event.preventDefault();
    advancePreview();
  }
  async function remove() {
    if (!selected || busy) return;
    busy = true;
    const id = selected.id, index = rows.findIndex(row => row.id === id);
    try {
      await request<void>('/api/cards/' + id, undefined, 'DELETE');
      window.dispatchEvent(new CustomEvent('zikron-card-deleted', { detail: id }));
      dialogOpen = false;
      checked.delete(id);
      snackbar('Card deleted.', undefined, true);
      await refreshBrowse('', Math.max(0, index), false);
    } catch(e) { error = message(e); } finally { busy = false; }
  }
  async function add() {
    busy = true; error = '';
    try {
      const card = await createCard(addDeck, addType, addFields, addTags.split(',').map(x => x.trim()).filter(Boolean));
      window.dispatchEvent(new CustomEvent('zikron-card-added', { detail: card }));
      dialogOpen = false;
      if (!matchesFilter(card)) { checked.clear(); filter = {kind:'all', value:''}; }
      snackbar('Card added.', undefined, true);
      await refreshBrowse(card.id, 0, false); await revealSelected(); mobileDetail = true;
    } catch(e) { error = message(e); } finally { busy = false; }
  }
  async function rowKey(event: KeyboardEvent, index: number) {
    if (event.target instanceof Element && event.target.closest('.selection-cell')) return;
    if (event.key === 'Enter' || event.key === ' ') { event.preventDefault(); void select(rows[index].id); return; }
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
      checked.clear();
      ++listVersion; listController?.abort();
      ++detailVersion; detailController?.abort();
      loading = false; loadingMore = false; detailLoading = false; loadMoreFailed = false;

      if (filter.kind === 'deckId' && filter.value === id) {
        filter = { kind: 'all', value: '' };
        rows = []; total = 0; nextPage = 0;
      }
      if (selected?.deckId === id || !selected) {
        selected = null; selectedId = ''; editing = false;
        fields = {}; draftTags = []; newTag = '';
        mobileDetail = false;
      }
    };
    window.addEventListener('zikron-deck-deleted', deleted);
    return () => window.removeEventListener('zikron-deck-deleted', deleted);
  });

  $effect(() => {
    if (active && !loading && !loadingMore && !busy && !listFailed && !loadMoreFailed && rows.length && hasMore
      && (!mobileDetail || listScroll?.clientHeight) && !showFilters && listScroll) void tick().then(checkLoadMore);
  });
  $effect(() => {
    if (active) untrack(() => { if (!busy) void refreshBrowse(); });
  });
</script>

<svelte:window onresize={checkLoadMore} onkeydown={previewKey} />
<div class="page-header browse-header">
  <div class="browse-heading">
    <h1>Browse</h1>
    <p class="browse-result-count" role="status">{loading && !rows.length ? 'Loading cards…' : listFailed && !rows.length ? 'Results unavailable' : total.toLocaleString() + (total === 1 ? ' result' : ' results')}</p>
  </div>
  <div class="page-actions">
    <div class="mobile-filters"><Button variant="outlined" iconType="left" aria-expanded={showFilters} onclick={() => showFilters = !showFilters}><Icon name="manage_search" size={20}/> Filters</Button></div>
    <Button iconType="left" onclick={() => open('add')} disabled={busy || !decks.length || !types.length}><Icon name="add" size={20}/> Add card</Button>
  </div>
</div>
<div class="browse-layout" class:mobile-detail={mobileDetail} class:filters-visible={showFilters}>
  <aside class="browse-filters" class:filters-open={showFilters} aria-label="Card filters">
    <h2 class="filter-title">Filters</h2>
    <div class="browse-search"><TextFieldOutlined label="Search cards" disabled leadingIcon={materialIcon('search')} /></div>
    <ul class="filter-list">
      <ListItem headline="All Cards" aria-current={filter.kind === 'all' ? 'true' : undefined} onclick={() => setFilter('all')}>
        {#snippet leading()}<Icon name="cards_stack" />{/snippet}
      </ListItem>
    </ul>
    {#each [{title:'Decks',kind:'deckId',icon:'cards_stack'}, {title:'Card Types',kind:'cardTypeId',icon:'article'}, {title:'Card State',kind:'reviewPhase',icon:'school'}, {title:'Tags',kind:'tag',icon:'label'}] as group}
      <details open>
        <summary class="m3-layer"><Icon name={group.icon} />{group.title}<span class="filter-expand"><Icon name="expand_more" /></span></summary>
        <ul class="filter-list nested">
          {#if group.kind === 'tag'}
            <ListItem headline="Untagged" aria-current={filter.kind === 'untagged' ? 'true' : undefined}
              onclick={() => setFilter('untagged')}>
              {#snippet leading()}<span class="filter-item-icon"><Icon name="label_off" size={20}/></span>{/snippet}
            </ListItem>
          {/if}
          {#each (group.kind === 'deckId' ? decks : group.kind === 'cardTypeId' ? types : group.kind === 'reviewPhase' ? phases : tags.map(tag => ({id:tag,name:tag}))) as item (item.id)}
            <ListItem headline={item.name || '(empty tag)'} aria-current={filter.kind === group.kind && filter.value === item.id ? 'true' : undefined}
              onclick={() => setFilter(group.kind as Filter['kind'],item.id)}>
              {#snippet leading()}
                {#if group.kind === 'deckId' && 'icon' in item && item.icon}
                  <Emoji value={item.icon}/>
                {:else}
                  <span class="filter-item-icon"><Icon name={group.kind === 'reviewPhase' ? phases.find(phase => phase.id === item.id)!.icon : group.icon} size={20}/></span>
                {/if}
              {/snippet}
            </ListItem>
          {/each}
        </ul>
      </details>
    {/each}
  </aside>
  <div class="browse-main">
    <section class="browse-list" aria-label="Cards">
      {#if checked.size}
        <div class="table-selection" role="status"><span>{checked.size} selected</span><Button variant="text" onclick={() => checked.clear()}>Clear selection</Button></div>
      {/if}
      <div class="browse-table-scroll" bind:this={listScroll} onscroll={checkLoadMore}>
        <table aria-label="Card list" aria-busy={loading}>
          <thead><tr>
            <th class="selection-cell" scope="col">
              <label><Checkbox><input type="checkbox" aria-label="Select all loaded cards" checked={allChecked}
                {@attach (node: HTMLInputElement) => { $effect(() => { node.indeterminate = someChecked && !allChecked; }); }}
                disabled={!rows.length || loading} onchange={e => checkLoaded(e.currentTarget.checked)}/></Checkbox></label>
            </th>
            {#each [{label:'Sort Field',key:'sortField'}, {label:'Answer',key:''}, {label:'Due date',key:'dueDate'}, {label:'Date modified',key:'dateModified'}] as col}
              <th scope="col" aria-sort={sort === col.key ? direction === 'asc' ? 'ascending' : 'descending' : undefined}>
                {#if col.key}<button class="m3-layer" onclick={() => sortBy(col.key)}>{col.label}{#if sort === col.key}<Icon name={direction === 'asc' ? 'arrow_upward' : 'arrow_downward'} size={20}/>{/if}</button>{:else}{col.label}{/if}
              </th>
            {/each}
          </tr></thead>
          <tbody>{#each rows as row,index (row.id)}
            <tr tabindex={selectedId === row.id ? 0 : -1} aria-selected={checked.has(row.id)} data-current={selectedId === row.id}
              class:current={selectedId === row.id} class:checked={checked.has(row.id)}
              onclick={event => { if (!(event.target instanceof Element && event.target.closest('.selection-cell'))) void select(row.id); }}
              onkeydown={e => rowKey(e,index)}>
              <td class="selection-cell"><label><Checkbox><input type="checkbox" aria-label={'Select ' + (row.sortField || 'untitled card')} checked={checked.has(row.id)} onchange={e => checkRow(row.id,e.currentTarget.checked)}/></Checkbox></label></td>
              <td><bdi>{row.sortField || '—'}</bdi></td><td><bdi>{row.answer || '—'}</bdi></td>
              <td>{row.dueDate === null ? 'New' : new Date(row.dueDate * 1000).toLocaleDateString()}</td><td title={new Date(row.dateModified * 1000).toLocaleString()}>{date(row.dateModified)}</td>
            </tr>
          {/each}</tbody>
        </table>
        {#if !rows.length}<p class="browse-empty">{loading ? 'Loading cards…' : listFailed ? 'Could not load cards.' : 'No cards match this filter.'}</p>{/if}
        {#if loadingMore || listFailed || loadMoreFailed}
          <div class="browse-list-status" role="status">
            {#if loadingMore}Loading more cards…
            {:else if listFailed}<Button variant="text" onclick={retryList}>Retry loading cards</Button>
            {:else if loadMoreFailed}<Button variant="text" onclick={loadMore}>Retry loading more</Button>{/if}
          </div>
        {/if}
      </div>
    </section>
    <section class="browse-editor" aria-label="Card fields" aria-busy={detailLoading}>
      <header class="browse-toolbar">
        <div class="mobile-back"><Button variant="text" iconType="full" aria-label="Back to card list" title="Back to card list" onclick={() => {mobileDetail=false;}}><Icon name="arrow_back"/></Button></div>
        <span class="muted">{selected ? types.find(t => t.id === selected.cardTypeId)?.name : detailLoading ? 'Loading…' : 'Select a card'}</span>
        <div class="browse-tools">
          <Button variant="text" iconType="full" title="Preview card" aria-label="Preview card" disabled={!selected || busy} onclick={() => open('preview')}><Icon name="visibility"/></Button>
          <Button variant="text" iconType="full" style="--m3c-primary: var(--m3c-error)" title="Delete card" aria-label="Delete card" disabled={!selected || busy || dirty} onclick={() => open('delete')}><Icon name="delete"/></Button>
          {#if editing}<Button variant="text" disabled={busy} onclick={cancel}>Cancel</Button>{/if}
          <Button variant={editing ? 'filled' : 'tonal'} iconType="left" title={editing ? 'Save card' : 'Edit card'} aria-label={editing ? 'Save card' : 'Edit card'} disabled={!selected || busy} onclick={() => {if(editing)void save();else editing=true;}}><Icon name={editing ? 'save' : 'edit'} size={20}/> {editing ? 'Save' : 'Edit'}</Button>
        </div>
      </header>
      <div class="browse-fields">
        {#if detailFailed && !selected}
          <div class="browse-empty"><p>Could not load this card.</p><Button variant="text" onclick={() => select(selectedId, mobileDetail)}>Retry</Button></div>
        {:else if selected}
          {#each definitions as field (field.id)}
            <div class="browse-field">
              <div class="browse-field-box" class:editing>
                <label for={'edit-'+field.id} title={field.name}>{field.name}</label>
                <div class="browse-field-content" dir="auto">{@html sanitize(selected.fields[field.id] ?? '')}</div>
                <textarea class="browse-field-source" id={'edit-'+field.id} dir="auto"
                  readonly={!editing} disabled={busy} tabindex={editing ? 0 : -1}
                  value={fields[field.id] ?? ''} placeholder="Edit HTML content" oninput={e => fields[field.id]=e.currentTarget.value} rows="3"></textarea>
              </div>
            </div>
          {/each}
          <section class="browse-tags-section" aria-label="Card tags">
            <h3>Tags</h3>
            {#if editing}
              <form class="tag-input-row" onsubmit={event => { event.preventDefault(); addTag(); }}>
                <TextFieldOutlined label="Tag name" bind:value={newTag} disabled={busy} />
                <Button variant="text" type="submit" disabled={busy || !newTag.trim()}>Add</Button>
              </form>
            {/if}
            <div class="browse-tags">
              {#each (editing ? draftTags : selected.tags) as tag (tag)}
                {#if editing}
                  <Chip variant="input" trailingIcon={materialIcon('close')} disabled={busy}
                    onclick={() => draftTags=draftTags.filter(value => value !== tag)} aria-label={'Remove tag ' + tag} title={'Remove tag ' + tag}><bdi>{tag || '(empty tag)'}</bdi></Chip>
                {:else}
                  <span class="tag-chip"><bdi>{tag || '(empty tag)'}</bdi></span>
                {/if}
              {:else}
                <p class="muted">No tags</p>
              {/each}
            </div>
          </section>
        {/if}
      </div>
    </section>
  </div>
</div>
<Dialog id="browse-dialog" data-mode={modal} headline={dialogTitle} aria-label={dialogTitle} bind:open={dialogOpen} closedby="closerequest"
  oncancel={e => {if(busy)e.preventDefault();}} onclose={() => { modal=null; error=''; }}>
  {#if modal === 'delete'}<p>Delete “{selected?.sortField || 'Untitled card'}”? This permanently removes the card.</p>
  {:else if modal === 'preview' && selected}
    <div class="preview-content">
      {#each cardPresentation(types.find(type => type.id === selected?.cardTypeId)) as field (field.id)}
        <div class="card-field" class:answer={field.separator} class:preview-concealed={field.answer && !revealed}>
          <div class="card-html" dir="auto">{@html sanitize(fields[field.id] ?? '')}</div>
        </div>
      {/each}
    </div>
  {:else if modal === 'add'}
    <form id="browse-add-form" class="form-stack" onsubmit={e => {e.preventDefault();void add();}}>
      <SelectOutlined label="Deck" width="100%" options={decks.map(deck => ({text:deck.name,value:deck.id}))} bind:value={addDeck} disabled={busy}/>
      <SelectOutlined label="Card type" width="100%" options={types.map(type => ({text:type.name,value:type.id}))} bind:value={addType} disabled={busy} onchange={() => addFields={}}/>
      {#each addDefinitions as field (field.id)}
        <TextFieldOutlinedMultiline label={field.name} dir="auto" value={addFields[field.id] ?? ''} oninput={e => addFields[field.id]=e.currentTarget.value} disabled={busy} rows={3}/>
      {/each}
      <TextFieldOutlined label="Tags (comma-separated)" bind:value={addTags} disabled={busy}/>
    </form>
  {/if}
  {#if error}<p class="form-error" role="alert">{error}</p>{/if}
  {#snippet buttons()}
    {#if modal !== 'preview' || !revealed}
      <Button id="cancel-card-delete" variant="text" type="button" disabled={busy} onclick={() => dialogOpen=false}>{modal === 'preview' ? 'Close' : 'Cancel'}</Button>
    {/if}
    {#if modal === 'delete'}
      <Button type="button" style="--m3c-primary: var(--m3c-error); --m3c-on-primary: var(--m3c-on-error)" disabled={busy} onclick={remove}>Delete</Button>
    {:else if modal === 'preview'}
      <Button id="preview-action" type="button" style="min-width: 128px;" aria-keyshortcuts="Space" onclick={advancePreview}>{revealed ? 'Close' : 'Show answer'}</Button>
    {:else if modal === 'add'}
      <Button type="submit" form="browse-add-form" disabled={busy || !addDeck || !addType}>Add card</Button>
    {/if}
  {/snippet}
</Dialog>
