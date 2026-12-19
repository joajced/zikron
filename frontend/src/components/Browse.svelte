<script lang="ts">
  import { flushSync, onMount, tick, untrack } from 'svelte';
  import {
    Button,
    Checkbox,
    Chip,
    Dialog,
    FAB,
    Menu,
    MenuItem,
    SelectOutlined,
    TextFieldOutlined,
    TextFieldOutlinedMultiline,
    snackbar
  } from 'm3-svelte';
  import { SvelteSet } from 'svelte/reactivity';
  import { materialIcon } from '../lib/materialIcons';
  import Icon from './Icon.svelte';
  import CardPreview from './CardPreview.svelte';
  import Dropdown from './Dropdown.svelte';
  import {
    encodeIntegerId,
    readStored,
    request,
    writeStored,
    type Card,
    type Template,
    type Deck
  } from '../lib/api';
  import { sanitize, createCard } from '../lib/cardContent';
  let {
    active = false,
    reviewEditId,
    onReviewEditDone
  }: {
    active?: boolean;
    reviewEditId?: string;
    onReviewEditDone?: () => void;
  } = $props();
  type Row = Pick<
    Card,
    | 'id'
    | 'sortField'
    | 'dueDate'
    | 'dateModified'
    | 'dateCreated'
    | 'tags'
    | 'reviewPhase'
    | 'lastReviewDate'
  > & {
    answer: string;
    question: string;
    deckName: string;
    templateName: string;
    longStability: number | null;
    shortStability: number | null;
    difficulty: number | null;
  };
  type Column = { key: Exclude<keyof Row, 'id'>; label: string; width: number; sortable?: false };
  type ColumnKey = Column['key'];
  const columns: Column[] = [
    { key: 'deckName', label: 'Deck', width: 160 },
    { key: 'dateCreated', label: 'Date created', width: 184 },
    { key: 'dateModified', label: 'Date modified', width: 184 },
    { key: 'templateName', label: 'Template', width: 160 },
    { key: 'question', label: 'Question', width: 232, sortable: false },
    { key: 'answer', label: 'Answer', width: 232, sortable: false },
    { key: 'tags', label: 'Tags', width: 204, sortable: false },
    { key: 'sortField', label: 'Sort field', width: 220 },
    { key: 'reviewPhase', label: 'Review phase', width: 148 },
    { key: 'longStability', label: 'Long stability', width: 156 },
    { key: 'shortStability', label: 'Short stability', width: 160 },
    { key: 'difficulty', label: 'Difficulty', width: 128 },
    { key: 'dueDate', label: 'Due date', width: 144 },
    { key: 'lastReviewDate', label: 'Last review date', width: 184 }
  ];
  const pickerColumns = [...columns].sort((a, b) => a.label.localeCompare(b.label, 'en'));
  const defaultColumns: ColumnKey[] = ['sortField', 'answer', 'dueDate', 'dateModified'];
  const initialColumnOrder = [
    ...defaultColumns,
    ...columns.map(column => column.key).filter(key => !defaultColumns.includes(key))
  ];
  const columnsByKey = new Map(columns.map(column => [column.key, column]));
  const selectionWidth = 56;
  const minimumColumnWidth = 88;
  const maximumColumnWidth = 1200;
  const defaultTableWidth =
    selectionWidth +
    columns
      .filter(column => defaultColumns.includes(column.key))
      .reduce((sum, column) => sum + column.width, 0);
  const preferenceKey = 'zikron.browse-columns';
  let enabledColumns = $state<ColumnKey[]>(defaultColumns);
  let columnOrder = $state<ColumnKey[]>(initialColumnOrder);
  let customWidths = $state<Partial<Record<ColumnKey, number>>>({});
  let columnPreferencesReady = $state(false);
  let tableViewportWidth = $state(0);
  const visibleColumns = $derived(
    columnOrder.filter(key => enabledColumns.includes(key)).map(key => columnsByKey.get(key)!)
  );
  const extraDefaultWidth = $derived(
    Math.max(0, tableViewportWidth - defaultTableWidth) / defaultColumns.length
  );
  const tableWidth = $derived(
    selectionWidth + visibleColumns.reduce((sum, column) => sum + columnWidth(column), 0)
  );
  const overlayScrollbarClearance = 20;
  const tableFillWidth = $derived(
    tableWidth > tableViewportWidth ? overlayScrollbarClearance : tableViewportWidth - tableWidth
  );
  let columnPicker = $state<HTMLDivElement>();
  let columnMenu = $state<HTMLDivElement>();
  let columnMenuOpen = $state(false);
  let drag = $state<{ key: ColumnKey; pointerId: number; x: number; width: number } | null>(null);
  type ColumnDrop = { target: ColumnKey; before: boolean };
  type ColumnMove = {
    key: ColumnKey;
    pointerId: number;
    header: HTMLTableCellElement;
    startX: number;
    x: number;
    y: number;
  };
  let columnMove: ColumnMove | null = null;
  let movingColumn = $state<ColumnKey | null>(null);
  let columnDrop = $state<ColumnDrop | null>(null);
  let reorderAnnouncement = $state('');
  let columnMoveFrame = 0;
  let suppressSortClick = false;
  const numberFormat = new Intl.NumberFormat(undefined, { maximumSignificantDigits: 8 });
  type Filter = {
    kind: 'all' | 'deckId' | 'templateId' | 'tag' | 'untagged' | 'reviewPhase';
    value: string;
  };
  let decks = $state<Deck[]>([]);
  let templates = $state<Template[]>([]);
  let tags = $state<string[]>([]);
  const phases = [
    { id: '0', name: 'New', icon: 'fiber_new' },
    { id: '1', name: 'Learning', icon: 'school' },
    { id: '2', name: 'Review', icon: 'calendar_clock' }
  ];
  const filterGroups = $derived([
    { title: 'Decks', kind: 'deckId', icon: 'cards_stack', items: decks },
    { title: 'Templates', kind: 'templateId', icon: 'list_alt', items: templates },
    { title: 'Card State', kind: 'reviewPhase', icon: 'school', items: phases },
    { title: 'Tags', kind: 'tag', icon: 'label', items: tags.map(tag => ({ id: tag, name: tag })) }
  ] as const);

  let pendingTemplateFilter = '';
  let filter = $state<Filter>({ kind: 'all', value: '' });
  let searchInput = $state('');
  let appliedSearch = $state('');
  let searchField = $state<HTMLInputElement>();
  let searchOpen = $state(false);
  let searchTrigger = $state<HTMLDivElement>();

  const batchSize = 50;
  let rows = $state<Row[]>([]);
  let total = $state(0);
  let nextPage = $state(0);
  let loading = $state(false);
  let listFailed = $state(false);
  let loadingMore = $state(false);
  let loadMoreFailed = $state(false);
  let sort = $state('sortField');
  let direction = $state('asc');
  const hasMore = $derived(nextPage * batchSize < total);

  let selected = $state<Card | null>(null);
  let selectedId = $state('');
  let fields = $state<Record<string, string>>({});
  let draftTags = $state<string[]>([]);
  let editing = $state(false);
  let busy = $state(false);
  let detailLoading = $state(false);
  let detailFailed = $state(false);
  let error = $state('');

  // Select all can include cards from result pages that have yet to load.
  const checked = new SvelteSet<string>();
  const excluded = new SvelteSet<string>();
  let allMatching = $state(false);
  let focusedId = $state('');
  let rangeAnchor = '';
  let beforeSelectAll = '';
  const selectionCount = $derived(allMatching ? Math.max(0, total - excluded.size) : checked.size);
  const allChecked = $derived(total > 0 && selectionCount === total);
  const singleId = $derived(
    selectionCount === 1
      ? allMatching
        ? rows.find(row => !excluded.has(row.id))?.id
        : [...checked][0]
      : undefined
  );
  const tabStop = $derived(
    rows.some(row => row.id === focusedId) ? focusedId : (singleId ?? rows[0]?.id)
  );
  let headerHeight = $state(0);

  function isSelected(id: string) {
    return allMatching ? !excluded.has(id) : checked.has(id);
  }

  function selectOnly(id = '') {
    allMatching = false;
    excluded.clear();
    checked.clear();
    if (id) checked.add(id);
    rangeAnchor = id;
  }

  function setMembership(id: string, value: boolean) {
    if (allMatching) {
      if (value) excluded.delete(id);
      else excluded.add(id);
    } else {
      if (value) checked.add(id);
      else checked.delete(id);
    }
  }

  function checkRow(id: string, input?: HTMLInputElement) {
    const value = !isSelected(id);
    if (!loading && (value || selectionCount > 1) && canLeave()) {
      setMembership(id, value);
      focusedId = id;
      rangeAnchor = id;
      void syncEditor(false);
    }
    if (input) input.checked = isSelected(id);
  }

  function checkAll(input: HTMLInputElement) {
    if (rows.length && !loading && canLeave()) {
      if (input.checked) {
        beforeSelectAll = rows.some(row => row.id === focusedId)
          ? focusedId
          : (singleId ?? rows[0].id);
        selectOnly();
        allMatching = true;
      } else {
        const id = rows.find(row => row.id === beforeSelectAll)?.id ?? rows[0].id;
        selectOnly(id);
        focusedId = id;
      }
      void syncEditor(false);
    }
    input.checked = allChecked;
    input.indeterminate = selectionCount > 0 && !allChecked;
  }

  async function extendRange(index: number, anchorId: string) {
    if (loading || !canLeave()) return;
    const anchorIndex = rows.findIndex(row => row.id === anchorId);
    const anchor = anchorIndex < 0 ? index : anchorIndex;
    selectOnly();
    for (const row of rows.slice(Math.min(anchor, index), Math.max(anchor, index) + 1))
      checked.add(row.id);
    rangeAnchor = rows[anchor].id;
    focusedId = rows[index].id;
    await syncEditor(false);
  }

  function selectionBody() {
    return allMatching
      ? { filter: Object.fromEntries(resultParams()), except: [...excluded] }
      : { ids: [...checked] };
  }
  let mobileDetail = $state(false);
  let showFilters = $state(false);
  let viewportWidth = $state<number>();
  const compactEditor = $derived(viewportWidth !== undefined && viewportWidth <= 1000);
  let keyboardInset = $state(0);
  let cardListPosition = { top: 0, left: 0 };
  const dialogTitles = {
    preview: 'Preview',
    delete: 'Delete card?',
    add: 'Add card',
    'bulk-tags': 'Add tags',
    'change-deck': 'Change deck'
  };
  let modal = $state<keyof typeof dialogTitles | 'bulk-delete' | null>(null);
  let dialogOpen = $state(false);
  let cardMenu = $state<HTMLDivElement>();
  let revealed = $state(false);

  let newCardDeckId = $state('1');
  let newCardTemplateId = $state('1');
  let newCardFields = $state<Record<string, string>>({});
  let newCardTags = $state('');
  let newTag = $state('');
  let moveDecks = $state<Deck[]>([]);
  let destinationDeckId = $state('');
  let bulkDeletion = $state<{ token: string; count: number } | null>(null);
  let bulkTags = $state('');
  const dialogTitle = $derived.by(() => {
    if (modal === 'bulk-delete') {
      const count = bulkDeletion?.count;
      return `Delete ${count?.toLocaleString()} ${count === 1 ? 'card' : 'cards'}?`;
    }
    return dialogTitles[modal ?? 'preview'];
  });
  // Request versions keep a late response from replacing a newer search or selection.
  let listVersion = 0;
  let detailVersion = 0;
  let listController: AbortController | undefined;
  let detailController: AbortController | undefined;
  let listScroll = $state<HTMLDivElement>();
  const selectedTemplate = $derived(
    templates.find(template => template.id === selected?.templateId)
  );
  const definitions = $derived(selectedTemplate?.fieldDefinitions ?? []);
  const newCardDefinitions = $derived(
    templates.find(template => template.id === newCardTemplateId)?.fieldDefinitions ?? []
  );
  const tagsToSave = $derived.by(() => {
    const tag = newTag.trim();
    return tag && !draftTags.includes(tag) ? [...draftTags, tag] : draftTags;
  });
  const dirty = $derived.by(() => {
    const card = selected;
    if (!card) return false;
    const entries = Object.entries(fields);
    if (
      entries.length !== Object.keys(card.fields).length ||
      entries.some(([id, value]) => card.fields[id] !== value)
    )
      return true;
    const savedTags = new Set(card.tags);
    return tagsToSave.length !== savedTags.size || tagsToSave.some(tag => !savedTags.has(tag));
  });
  const showCardFab = $derived(compactEditor && !!selected && !busy && (!editing || dirty));
  function columnWidth(column: Column) {
    return (
      customWidths[column.key] ??
      Math.floor(column.width + (defaultColumns.includes(column.key) ? extraDefaultWidth : 0))
    );
  }

  function limitWidth(width: number) {
    return Math.max(minimumColumnWidth, Math.min(maximumColumnWidth, Math.round(width)));
  }

  function loadColumnPreferences() {
    const saved = readStored<{ enabled?: unknown; widths?: unknown; order?: unknown } | null>(
      localStorage,
      preferenceKey,
      null
    );
    const currentKey = (key: unknown) => (key === 'cardTypeName' ? 'templateName' : key);
    if (Array.isArray(saved?.enabled)) {
      const keys = saved.enabled.map(currentKey);
      const available = columns
        .filter(column => keys.includes(column.key))
        .map(column => column.key);
      if (available.length) enabledColumns = available;
    }
    if (Array.isArray(saved?.order)) {
      const known = saved.order
        .map(currentKey)
        .filter(
          (key): key is ColumnKey => typeof key === 'string' && columnsByKey.has(key as ColumnKey)
        );
      columnOrder = [...new Set([...known, ...initialColumnOrder])];
    }
    if (saved?.widths && typeof saved.widths === 'object') {
      const widths = saved.widths as Record<string, unknown>;
      for (const column of columns) {
        const width =
          widths[column.key] ?? (column.key === 'templateName' ? widths.cardTypeName : undefined);
        if (typeof width === 'number' && Number.isFinite(width))
          customWidths[column.key] = limitWidth(width);
      }
    }
    columnPreferencesReady = true;
  }

  function columnText(row: Row, key: ColumnKey): string {
    switch (key) {
      case 'dueDate':
        return row.dueDate == null ? 'New' : new Date(row.dueDate * 1000).toLocaleDateString();
      case 'dateCreated':
      case 'dateModified':
      case 'lastReviewDate': {
        const value = row[key];
        return value == null ? '—' : date(value);
      }
      case 'reviewPhase':
        return phases[row.reviewPhase]?.name ?? '—';
      case 'longStability':
      case 'shortStability':
      case 'difficulty': {
        const value = row[key];
        return value == null ? '—' : numberFormat.format(value);
      }
      case 'tags':
        return row.tags?.join(', ') || '—';
      default:
        return row[key] || '—';
    }
  }

  function closeColumnMenu(restoreFocus: boolean) {
    columnMenuOpen = false;
    if (restoreFocus) columnPicker?.querySelector('button')?.focus();
  }

  async function toggleColumnMenu(focusLast = false) {
    if (columnMenuOpen) {
      closeColumnMenu(true);
      return;
    }
    columnMenuOpen = true;
    await tick();
    const items = columnMenu?.querySelectorAll<HTMLButtonElement>('button:not(:disabled)');
    items?.[focusLast ? items.length - 1 : 0]?.focus();
  }

  function columnPickerKey(event: KeyboardEvent) {
    if (event.key === 'ArrowDown' || event.key === 'ArrowUp') {
      event.preventDefault();
      if (!columnMenuOpen) void toggleColumnMenu(event.key === 'ArrowUp');
    } else if (event.key === 'Escape' && columnMenuOpen) {
      closeColumnMenu(true);
    }
  }

  function toggleColumn(key: ColumnKey) {
    if (enabledColumns.includes(key)) {
      if (enabledColumns.length === 1) return;
      enabledColumns = enabledColumns.filter(column => column !== key);
    } else enabledColumns = [...enabledColumns, key];
    closeColumnMenu(true);
  }

  function columnMenuKey(event: KeyboardEvent) {
    if (event.key === 'Escape') {
      event.preventDefault();
      closeColumnMenu(true);
      return;
    }
    const items = [
      ...(columnMenu?.querySelectorAll<HTMLButtonElement>('button:not(:disabled)') ?? [])
    ];
    if (!items.length || !['ArrowUp', 'ArrowDown', 'Home', 'End'].includes(event.key)) return;
    event.preventDefault();
    const index = items.indexOf(document.activeElement as HTMLButtonElement);
    const next =
      event.key === 'Home'
        ? 0
        : event.key === 'End'
          ? items.length - 1
          : (index + (event.key === 'ArrowUp' ? -1 : 1) + items.length) % items.length;
    items[next]?.focus();
  }

  function closeOutsideColumnMenu(event: Event) {
    if (columnMenuOpen && event.target instanceof Node && !columnPicker?.contains(event.target))
      closeColumnMenu(false);
  }

  function reorderColumn(key: ColumnKey, drop: ColumnDrop) {
    if (key === drop.target) return;
    const reordered = columnOrder.filter(column => column !== key);
    const targetIndex = reordered.indexOf(drop.target);
    if (targetIndex < 0) return;
    reordered.splice(targetIndex + (drop.before ? 0 : 1), 0, key);
    const reorderedVisible = reordered.filter(column => enabledColumns.includes(column));
    const position = reorderedVisible.indexOf(key);
    if (position === visibleColumns.findIndex(column => column.key === key)) return;
    columnOrder = reordered;
    reorderAnnouncement = `${columnsByKey.get(key)?.label} moved to column ${position + 1} of ${reorderedVisible.length}.`;
  }

  function startColumnMove(
    event: PointerEvent & { currentTarget: HTMLTableCellElement },
    key: ColumnKey
  ) {
    if (
      !event.isPrimary ||
      event.button !== 0 ||
      drag ||
      (event.target instanceof Element && event.target.closest('.browse-column-resizer'))
    )
      return;
    suppressSortClick = false;
    if (visibleColumns.length < 2) return;
    columnMove = {
      key,
      pointerId: event.pointerId,
      header: event.currentTarget,
      startX: event.clientX,
      x: event.clientX,
      y: event.clientY
    };
  }

  function updateColumnDrop(move: ColumnMove, viewport: DOMRect) {
    const header = move.header.getBoundingClientRect();
    if (
      move.y < header.top ||
      move.y > header.bottom ||
      move.x < viewport.left ||
      move.x > viewport.right
    ) {
      columnDrop = null;
      return false;
    }
    const headers =
      move.header.parentElement?.querySelectorAll<HTMLTableCellElement>('th[data-column-key]');
    if (!headers?.length) return false;
    let target: HTMLTableCellElement = headers[headers.length - 1];
    for (const cell of headers) {
      if (move.x < cell.getBoundingClientRect().right) {
        target = cell;
        break;
      }
    }
    const bounds = target.getBoundingClientRect();
    const key = target.dataset.columnKey as ColumnKey;
    const before = move.x < bounds.left + bounds.width / 2;
    if (key === move.key) columnDrop = null;
    else if (columnDrop?.target !== key || columnDrop.before !== before)
      columnDrop = { target: key, before };
    return true;
  }

  function scrollDuringColumnMove() {
    columnMoveFrame = 0;
    if (!columnMove || !movingColumn || !listScroll) return;
    const viewport = listScroll.getBoundingClientRect();
    if (!updateColumnDrop(columnMove, viewport)) return;
    const edge = 36;
    const offset =
      columnMove.x < viewport.left + edge
        ? columnMove.x - (viewport.left + edge)
        : Math.max(0, columnMove.x - (viewport.right - edge));
    if (offset === 0) return;
    const previous = listScroll.scrollLeft;
    listScroll.scrollLeft += Math.sign(offset) * Math.max(2, Math.round(Math.abs(offset) / 3));
    if (listScroll.scrollLeft !== previous) {
      updateColumnDrop(columnMove, viewport);
      columnMoveFrame = requestAnimationFrame(scrollDuringColumnMove);
    }
  }

  function trackColumnMove(event: PointerEvent) {
    if (!columnMove || columnMove.pointerId !== event.pointerId || !listScroll) return;
    columnMove.x = event.clientX;
    columnMove.y = event.clientY;
    if (!movingColumn) {
      if (Math.abs(columnMove.x - columnMove.startX) < 6) return;
      columnMove.header.setPointerCapture(event.pointerId);
      movingColumn = columnMove.key;
      suppressSortClick = true;
    }
    updateColumnDrop(columnMove, listScroll.getBoundingClientRect());
    if (!columnMoveFrame) columnMoveFrame = requestAnimationFrame(scrollDuringColumnMove);
  }

  function cancelColumnMove() {
    const move = columnMove;
    columnMove = null;
    movingColumn = null;
    columnDrop = null;
    if (columnMoveFrame) cancelAnimationFrame(columnMoveFrame);
    columnMoveFrame = 0;
    if (move?.header.hasPointerCapture(move.pointerId))
      move.header.releasePointerCapture(move.pointerId);
  }

  function finishColumnMove(event: PointerEvent) {
    if (!columnMove || columnMove.pointerId !== event.pointerId) return;
    if (event.type === 'pointerup' && movingColumn && listScroll) {
      columnMove.x = event.clientX;
      columnMove.y = event.clientY;
      updateColumnDrop(columnMove, listScroll.getBoundingClientRect());
      if (columnDrop) reorderColumn(columnMove.key, columnDrop);
    }
    cancelColumnMove();
  }

  function browseWindowKey(event: KeyboardEvent) {
    if (event.key === 'Escape' && columnMove) {
      event.preventDefault();
      cancelColumnMove();
      return;
    }
    previewKey(event);
  }

  function clickColumnSort(event: MouseEvent, key: ColumnKey) {
    if (event.detail === 0 || !suppressSortClick) void sortBy(key);
  }

  function startResize(event: PointerEvent & { currentTarget: HTMLElement }, column: Column) {
    if (!event.isPrimary || event.button !== 0) return;
    event.preventDefault();
    const handle = event.currentTarget;
    handle.focus({ preventScroll: true });
    handle.setPointerCapture(event.pointerId);
    drag = {
      key: column.key,
      pointerId: event.pointerId,
      x: event.clientX,
      width: columnWidth(column)
    };
  }

  function moveResize(event: PointerEvent) {
    if (!drag || drag.pointerId !== event.pointerId) return;
    customWidths[drag.key] = limitWidth(drag.width + event.clientX - drag.x);
  }

  function endResize(event: PointerEvent) {
    if (drag?.pointerId === event.pointerId) drag = null;
  }

  async function columnHandleKey(
    event: KeyboardEvent & { currentTarget: HTMLElement },
    column: Column
  ) {
    if (event.key !== 'ArrowLeft' && event.key !== 'ArrowRight') return;
    event.preventDefault();
    const delta = event.key === 'ArrowRight' ? 1 : -1;
    if (event.altKey) {
      const index = visibleColumns.findIndex(visible => visible.key === column.key);
      const neighbor = visibleColumns[index + delta];
      if (!neighbor) return;
      const handle = event.currentTarget;
      reorderColumn(column.key, { target: neighbor.key, before: delta < 0 });
      await tick();
      handle.focus();
      return;
    }
    const step = event.shiftKey ? 32 : 8;
    customWidths[column.key] = limitWidth(columnWidth(column) + delta * step);
  }

  function message(failure: unknown) {
    return failure instanceof Error ? failure.message : 'Request failed.';
  }

  function notifyError(failure: unknown, retry?: () => void) {
    if (active) snackbar(message(failure), retry ? { Retry: retry } : undefined, true, 8000);
  }

  function retryList() {
    if (!busy) void refreshBrowse(selectedId, 0, dirty);
  }

  async function refreshBrowse(prefer = selectedId, nearest = 0, preserveEditor = dirty) {
    loading = true;
    listFailed = false;
    try {
      await loadFilterChoices();
      if (pendingTemplateFilter && !dirty) {
        const requested = pendingTemplateFilter;
        pendingTemplateFilter = '';
        if (templates.some(template => template.id === requested)) {
          filter = { kind: 'templateId', value: requested };
          appliedSearch = '';
          searchInput = '';
          await resetResults();
          return;
        }
      } else if (pendingTemplateFilter) {
        snackbar('Save or cancel your card edits before changing the filter.');
      }
      await loadRows(prefer, nearest, preserveEditor);
    } catch (failure) {
      listFailed = true;
      notifyError(failure, retryList);
      loading = false;
    }
  }

  function date(value: number | null) {
    return value === null
      ? 'New'
      : new Date(value * 1000).toLocaleString(undefined, {
          dateStyle: 'short',
          timeStyle: 'short'
        });
  }

  function canLeave() {
    if (busy || dirty) {
      snackbar('Save or cancel your changes before changing the results or selection.');
      return false;
    }
    return true;
  }

  async function loadFilterChoices() {
    const includeEmptyDefault = filter.kind === 'deckId' && filter.value === '1';
    [decks, templates, tags] = await Promise.all([
      request<Deck[]>('/api/decks?includeEmptyDefault=' + includeEmptyDefault),
      request<Template[]>('/api/templates'),
      request<string[]>('/api/tags')
    ]);
    if (
      (filter.kind === 'deckId' && !decks.some(deck => deck.id === filter.value)) ||
      (filter.kind === 'templateId' && !templates.some(template => template.id === filter.value))
    ) {
      filter = { kind: 'all', value: '' };
      selectOnly();
    }
  }

  async function select(id: string, openMobile = true) {
    if (busy || loading || (id !== selectedId && !canLeave())) return;
    selectOnly(id);
    focusedId = id;
    await syncEditor(openMobile);
  }

  function clearEditor() {
    ++detailVersion;
    detailController?.abort();
    detailLoading = false;
    detailFailed = false;
    selectedId = '';
    selected = null;
    editing = false;
    newTag = '';
    mobileDetail = false;
  }

  async function syncEditor(openMobile = mobileDetail, refresh = false) {
    const id = singleId;
    if (!id) {
      clearEditor();
      return;
    }
    if (openMobile && !mobileDetail && listScroll?.clientHeight) {
      cardListPosition = { top: listScroll.scrollTop, left: listScroll.scrollLeft };
    }
    mobileDetail = openMobile;
    if (id === selectedId && !refresh && (selected || detailLoading)) return;
    await loadDetail(id);
  }

  async function backToCardList() {
    if (!canLeave()) return;
    closeCardMenu();
    mobileDetail = false;
    await tick();
    listScroll?.scrollTo(cardListPosition);
    listScroll
      ?.querySelector<HTMLTableRowElement>('tbody tr[tabindex="0"]')
      ?.focus({ preventScroll: true });
  }

  async function loadDetail(id: string) {
    closeCardMenu();
    selectedId = id;
    selected = null;
    editing = false;
    newTag = '';
    detailLoading = true;
    detailFailed = false;
    const version = ++detailVersion;
    detailController?.abort();
    detailController = new AbortController();
    const signal = detailController.signal;
    try {
      const card = await request<Card>('/api/cards/' + id, undefined, 'GET', signal);
      if (version !== detailVersion) return;
      if (reviewEditId) {
        const template = await request<Template>(
          '/api/templates/' + card.templateId,
          undefined,
          'GET',
          signal
        );
        if (version !== detailVersion) return;
        templates = [template];
        editing = true;
      }
      selected = card;
      fields = { ...card.fields };
      draftTags = [...card.tags];
    } catch (failure) {
      if (version === detailVersion && !detailController?.signal.aborted) {
        detailFailed = true;
        notifyError(failure, () => {
          if (active && (reviewEditId === id || singleId === id)) void loadDetail(id);
        });
      }
    } finally {
      if (version === detailVersion) detailLoading = false;
    }
  }

  function resultParams() {
    const query = new URLSearchParams();
    if (filter.kind === 'untagged') query.set('untagged', 'true');
    else if (filter.kind !== 'all') query.set(filter.kind, filter.value);
    if (appliedSearch) query.set('search', appliedSearch);
    return query;
  }

  function fetchRows(page: number, signal?: AbortSignal) {
    const query = resultParams();
    query.set('page', String(page));
    query.set('sort', sort);
    query.set('direction', direction);
    return request<{ items: Row[]; total: number }>(
      '/api/cards?' + query,
      undefined,
      'GET',
      signal
    );
  }

  async function loadRows(prefer = '', nearest = 0, preserveEditor = false, reset = false) {
    const version = ++listVersion;
    listController?.abort();
    listController = new AbortController();
    const signal = listController.signal;
    ++detailVersion;
    detailController?.abort();
    detailLoading = false;
    const targetCount = reset ? batchSize : Math.max(batchSize, nextPage * batchSize, nearest + 1);
    const scrollTop = reset ? 0 : (listScroll?.scrollTop ?? 0);
    loading = true;
    loadingMore = false;
    loadMoreFailed = false;
    listFailed = false;
    try {
      const refreshed: Row[] = [];
      let loadedPages = 0;
      let matchCount = 0;
      let foundPreferredCard = !prefer;
      while (true) {
        const result = await fetchRows(loadedPages, signal);
        if (version !== listVersion) return;
        refreshed.push(...result.items);
        matchCount = result.total;
        loadedPages++;
        foundPreferredCard ||= result.items.some(row => row.id === prefer);

        const loadedCapacity = loadedPages * batchSize;
        const reachedEnd = !result.items.length || loadedCapacity >= matchCount;
        const loadedEnough = loadedCapacity >= targetCount && (foundPreferredCard || appliedSearch);
        if (reachedEnd || loadedEnough) break;
      }
      rows = refreshed;
      const loadedIds = new Set(rows.map(row => row.id));
      for (const id of checked) if (!loadedIds.has(id)) checked.delete(id);
      if (rows.length >= matchCount) {
        for (const id of excluded) if (!loadedIds.has(id)) excluded.delete(id);
      }
      total = matchCount;
      nextPage = loadedPages;
      if (prefer || reset || !selectionCount) {
        const id =
          rows.find(row => row.id === prefer)?.id ?? rows[Math.min(nearest, rows.length - 1)]?.id;
        selectOnly(id);
        focusedId = id ?? '';
      }
      if (!preserveEditor || selectedId !== singleId) await syncEditor(mobileDetail, true);
      await tick();
      if (version === listVersion && listScroll) listScroll.scrollTop = scrollTop;
    } catch (failure) {
      if (version === listVersion && !signal.aborted) {
        listFailed = true;
        notifyError(failure, retryList);
      }
    } finally {
      if (version === listVersion) loading = false;
    }
  }

  async function loadMore() {
    if (!active || loading || loadingMore || busy || listFailed || !hasMore) return;
    const version = listVersion,
      signal = listController?.signal;
    loadingMore = true;
    loadMoreFailed = false;
    try {
      const result = await fetchRows(nextPage, signal);
      if (version !== listVersion) return;
      const existing = new Set(rows.map(row => row.id));
      rows = [...rows, ...result.items.filter(row => !existing.has(row.id))];
      total = result.total;
      nextPage = result.items.length ? nextPage + 1 : Math.ceil(total / batchSize);
      if (!selectionCount && rows.length) selectOnly(rows[0].id);
      if (singleId && singleId !== selectedId) await syncEditor(false);
    } catch (failure) {
      if (version === listVersion && !signal?.aborted) {
        loadMoreFailed = true;
        notifyError(failure, () => void loadMore());
      }
    } finally {
      if (version === listVersion) loadingMore = false;
    }
  }

  function checkLoadMore() {
    if (
      !listFailed &&
      !loadMoreFailed &&
      listScroll &&
      listScroll.clientHeight > 0 &&
      listScroll.scrollHeight - listScroll.scrollTop - listScroll.clientHeight < 200
    )
      void loadMore();
  }

  async function revealSelected() {
    await tick();
    listScroll
      ?.querySelector<HTMLTableRowElement>('tr[data-current="true"]')
      ?.scrollIntoView({ block: 'nearest' });
  }

  async function resetResults() {
    selectOnly();
    clearEditor();
    rows = [];
    total = 0;
    nextPage = 0;
    showFilters = false;
    await loadRows('', 0, false, true);
  }

  async function setFilter(kind: Filter['kind'], value = '') {
    if (!canLeave()) return;
    filter = { kind, value };
    await resetResults();
  }

  function openSearch() {
    // Focus within the tap handler so iOS opens the keyboard.
    flushSync(() => {
      searchOpen = true;
    });
    searchField?.focus();
  }

  function closeSearch() {
    searchInput = appliedSearch;
    searchOpen = false;
    void tick().then(() => searchTrigger?.querySelector('button')?.focus({ preventScroll: true }));
  }

  async function submitSearch(event: SubmitEvent) {
    event.preventDefault();
    if (!canLeave()) return;
    appliedSearch = searchInput.trim();
    if (compactEditor) closeSearch();
    await resetResults();
  }

  async function clearSearch() {
    if (busy || (appliedSearch && !canLeave())) return;
    searchInput = '';
    searchField?.focus();
    if (appliedSearch) {
      appliedSearch = '';
      await resetResults();
    }
  }

  function matchesFilter(card: Card) {
    switch (filter.kind) {
      case 'all':
        return true;
      case 'deckId':
        return card.deckId === filter.value;
      case 'templateId':
        return card.templateId === filter.value;
      case 'tag':
        return card.tags.includes(filter.value);
      case 'untagged':
        return card.tags.length === 0;
      case 'reviewPhase':
        return String(card.reviewPhase) === filter.value;
    }
  }

  async function sortBy(column: string) {
    if (!canLeave()) return;
    direction = sort === column && direction === 'asc' ? 'desc' : 'asc';
    sort = column;
    await loadRows('', 0, false, true);
  }

  function editOrSave() {
    if (!selected || busy) return;
    if (editing) void save();
    else editing = true;
  }

  function cancel() {
    if (busy) return;
    if (reviewEditId) {
      onReviewEditDone?.();
      return;
    }
    if (!selected) return;
    fields = { ...selected.fields };
    draftTags = [...selected.tags];
    newTag = '';
    editing = false;
    error = '';
  }

  async function save() {
    if (!selected || busy || !editing || !dirty) return;
    busy = true;
    error = '';
    try {
      const card = await request<Card>(
        '/api/cards/' + selected.id,
        { fields, tags: tagsToSave },
        'PUT'
      );
      selected = card;
      fields = { ...card.fields };
      draftTags = [...card.tags];
      newTag = '';
      editing = false;
      window.dispatchEvent(new CustomEvent('zikron-card-updated', { detail: card }));
      snackbar('Card saved.', undefined, true);
      if (reviewEditId) {
        onReviewEditDone?.();
        return;
      }
      if (!appliedSearch && !matchesFilter(card)) {
        selectOnly();
        filter = { kind: 'all', value: '' };
      }
      await refreshBrowse(card.id, 0, true);
      await revealSelected();
    } catch (failure) {
      notifyError(failure);
    } finally {
      busy = false;
    }
  }

  function addTag() {
    if (!editing || busy) return;
    const tag = newTag.trim();
    if (tag && !draftTags.includes(tag)) draftTags = [...draftTags, tag];
    newTag = '';
  }

  function closeCardMenu() {
    if (cardMenu?.matches(':popover-open')) cardMenu.hidePopover();
  }

  function positionCardMenu(event: ToggleEvent) {
    if (event.newState !== 'open' || !cardMenu) return;
    const anchor = document.getElementById('browse-card-options')?.getBoundingClientRect();
    if (!anchor) return;
    const left = Math.max(
      8,
      Math.min(
        anchor.right - cardMenu.offsetWidth,
        document.documentElement.clientWidth - cardMenu.offsetWidth - 8
      )
    );
    const top =
      anchor.bottom + cardMenu.offsetHeight + 8 <= window.innerHeight
        ? anchor.bottom
        : Math.max(8, anchor.top - cardMenu.offsetHeight);
    cardMenu.style.left = `${left}px`;
    cardMenu.style.top = `${top}px`;
    cardMenu.style.visibility = 'visible';
    (cardMenu.querySelector<HTMLButtonElement>('button:not(:disabled)') ?? cardMenu).focus({
      preventScroll: true
    });
  }

  function deleteFromCardMenu() {
    closeCardMenu();
    void openCardDialog('delete');
  }

  async function openCardDialog(kind: typeof modal) {
    if (kind === 'add' && !canLeave()) return;
    if (kind === 'delete' && !canLeave()) return;
    error = '';
    modal = kind;
    revealed = false;
    if (kind === 'add') {
      newCardDeckId =
        filter.kind === 'deckId'
          ? filter.value
          : (decks.find(deck => deck.id === '1')?.id ?? decks[0]?.id ?? '');
      newCardTemplateId =
        filter.kind === 'templateId'
          ? filter.value
          : (templates.find(template => template.builtIn)?.id ?? templates[0]?.id ?? '');
      newCardFields = {};
      newCardTags = '';
    }
    dialogOpen = true;
    await tick();
    if (kind === 'delete' || kind === 'bulk-delete')
      document.getElementById('cancel-card-delete')?.focus();
    if (kind === 'preview') document.getElementById('preview-action')?.focus();
  }

  async function openChangeDeck() {
    closeCardMenu();
    if (!selected || !canLeave()) return;
    destinationDeckId = selected.deckId;
    moveDecks = [];
    busy = true;
    try {
      await openCardDialog('change-deck');
      moveDecks = await request<Deck[]>('/api/decks');
    } catch (failure) {
      error = message(failure);
    } finally {
      busy = false;
    }
  }

  async function moveCard() {
    const destination = moveDecks.find(deck => deck.id === destinationDeckId);
    if (!selected || !destination || selected.deckId === destination.id || !canLeave()) return;
    const index = Math.max(
      0,
      rows.findIndex(row => row.id === selectedId)
    );
    busy = true;
    error = '';
    try {
      const body = `{"deckId":${encodeIntegerId(destination.id)}}`;
      const card = await request<Card>(
        '/api/cards/' + selected.id + '/deck',
        undefined,
        'PATCH',
        undefined,
        body
      );
      selected = card;
      window.dispatchEvent(new CustomEvent('zikron-card-updated', { detail: card }));
      dialogOpen = false;
      snackbar('Card moved to ' + destination.name + '.', undefined, true);
      const prefer = matchesFilter(card) ? card.id : '';
      if (!prefer) selectOnly();
      await refreshBrowse(prefer, index, false);
      await revealSelected();
    } catch (failure) {
      error = message(failure);
    } finally {
      busy = false;
    }
  }

  async function prepareBulkDeletion() {
    if (selectionCount < 2 || loading || !canLeave()) return;
    busy = true;
    try {
      bulkDeletion = await request<{ token: string; count: number }>(
        '/api/cards/bulk-delete/preview',
        selectionBody()
      );
    } catch (failure) {
      notifyError(failure);
      return;
    } finally {
      busy = false;
    }
    await tick();
    if (active) await openCardDialog('bulk-delete');
  }

  async function deleteSelection() {
    if (!bulkDeletion || busy) return;
    busy = true;
    error = '';
    const nearest = Math.max(
      0,
      rows.findIndex(row => row.id === focusedId)
    );
    try {
      const result = await request<{ count: number; ids: string[] }>('/api/cards/bulk-delete', {
        token: bulkDeletion.token
      });
      for (const id of result.ids)
        window.dispatchEvent(new CustomEvent('zikron-card-deleted', { detail: id }));
      dialogOpen = false;
      selectOnly();
      snackbar(
        `${result.count.toLocaleString()} ${result.count === 1 ? 'card' : 'cards'} deleted`,
        undefined,
        true
      );
      await refreshBrowse('', nearest, false);
    } catch (failure) {
      error = message(failure);
    } finally {
      busy = false;
    }
  }

  async function addTagsToSelection() {
    if (selectionCount < 2 || busy) return;
    const tags = bulkTags
      .split(',')
      .map(tag => tag.trim())
      .filter(Boolean);
    if (!tags.length) return;
    busy = true;
    error = '';
    try {
      const result = await request<{ count: number }>('/api/cards/bulk-tags', {
        selection: selectionBody(),
        tags
      });
      dialogOpen = false;
      selectOnly();
      snackbar(
        result.count
          ? `Tags added to ${result.count.toLocaleString()} ${result.count === 1 ? 'card' : 'cards'}`
          : 'Selected cards already have these tags',
        undefined,
        true
      );
      await refreshBrowse('', 0, false);
    } catch (failure) {
      error = message(failure);
    } finally {
      busy = false;
    }
  }

  function rowClick(event: MouseEvent, index: number) {
    if (event.target instanceof Element && event.target.closest('input, label')) return;
    const id = rows[index].id;
    if (event.shiftKey) void extendRange(index, rangeAnchor || tabStop || id);
    else if (event.ctrlKey || event.metaKey) checkRow(id);
    else void select(id);
  }

  function advancePreview() {
    if (revealed) dialogOpen = false;
    else revealed = true;
  }

  function previewKey(event: KeyboardEvent) {
    if (
      !active ||
      !dialogOpen ||
      modal !== 'preview' ||
      event.code !== 'Space' ||
      event.repeat ||
      event.ctrlKey ||
      event.altKey ||
      event.metaKey ||
      (event.target instanceof Element &&
        event.target.closest('button, a, input, textarea, select, [contenteditable]'))
    )
      return;
    event.preventDefault();
    advancePreview();
  }

  async function deleteCard() {
    if (!selected || busy) return;
    busy = true;
    const id = selected.id,
      index = rows.findIndex(row => row.id === id);
    try {
      await request<void>('/api/cards/' + id, undefined, 'DELETE');
      window.dispatchEvent(new CustomEvent('zikron-card-deleted', { detail: id }));
      dialogOpen = false;
      selectOnly();
      snackbar('Card deleted.', undefined, true);
      await refreshBrowse('', Math.max(0, index), false);
    } catch (failure) {
      error = message(failure);
    } finally {
      busy = false;
    }
  }

  async function addCard() {
    busy = true;
    error = '';
    try {
      const card = await createCard(
        newCardDeckId,
        newCardTemplateId,
        newCardFields,
        newCardTags
          .split(',')
          .map(tag => tag.trim())
          .filter(Boolean)
      );
      window.dispatchEvent(new CustomEvent('zikron-card-added', { detail: card }));
      dialogOpen = false;
      if (!appliedSearch && !matchesFilter(card)) {
        selectOnly();
        filter = { kind: 'all', value: '' };
      }
      snackbar('Card added.', undefined, true);
      await refreshBrowse(card.id, 0, false);
      await revealSelected();
      await syncEditor(true);
    } catch (failure) {
      error = message(failure);
    } finally {
      busy = false;
    }
  }

  async function rowKey(event: KeyboardEvent, index: number) {
    if (event.target instanceof Element && event.target.closest('.selection-cell')) return;
    if (event.key === 'Enter' || event.key === ' ') {
      event.preventDefault();
      if (event.key === ' ') checkRow(rows[index].id);
      else void select(rows[index].id);
      return;
    }
    if (!['ArrowDown', 'ArrowUp', 'Home', 'End'].includes(event.key)) return;
    event.preventDefault();
    if (!canLeave() || loading) return;
    const version = listVersion;
    if (event.key === 'ArrowDown' && index === rows.length - 1 && hasMore) await loadMore();
    if (version !== listVersion || !rows.length) return;
    const next =
      event.key === 'Home'
        ? 0
        : event.key === 'End'
          ? rows.length - 1
          : Math.max(0, Math.min(rows.length - 1, index + (event.key === 'ArrowDown' ? 1 : -1)));
    if (event.shiftKey) void extendRange(next, rangeAnchor || rows[index].id);
    else if (event.ctrlKey || event.metaKey) focusedId = rows[next].id;
    else void select(rows[next].id, false);
    await tick();
    listScroll?.querySelectorAll<HTMLTableRowElement>('tbody tr')[next]?.focus();
  }
  onMount(() => {
    if (reviewEditId) {
      void loadDetail(reviewEditId);
      return () => {
        ++detailVersion;
        detailController?.abort();
      };
    }
    loadColumnPreferences();
    const deleted = (event: Event) => {
      const id = (event as CustomEvent<string>).detail;
      decks = decks.filter(deck => deck.id !== id);
      selectOnly(dirty ? selectedId : '');
      ++listVersion;
      listController?.abort();
      ++detailVersion;
      detailController?.abort();
      loading = false;
      loadingMore = false;
      detailLoading = false;
      loadMoreFailed = false;

      if (filter.kind === 'deckId' && filter.value === id) {
        filter = { kind: 'all', value: '' };
        rows = [];
        total = 0;
        nextPage = 0;
      }
      if (selected?.deckId === id || !selected) {
        selectOnly();
        selected = null;
        selectedId = '';
        editing = false;
        fields = {};
        draftTags = [];
        newTag = '';
        mobileDetail = false;
      }
    };
    const browseTemplate = (event: Event) => {
      pendingTemplateFilter = (event as CustomEvent<string>).detail;
    };
    const templateChanged = (event: Event) => {
      const { id, deleted: removed } = (event as CustomEvent<{ id: string; deleted: boolean }>)
        .detail;
      if (removed && selected?.templateId === id) {
        selectOnly();
        clearEditor();
        snackbar('The card you were editing was deleted with its template.');
      }
    };
    window.addEventListener('zikron-deck-deleted', deleted);
    window.addEventListener('zikron-browse-template', browseTemplate);
    window.addEventListener('zikron-template-changed', templateChanged);
    return () => {
      window.removeEventListener('zikron-deck-deleted', deleted);
      window.removeEventListener('zikron-browse-template', browseTemplate);
      window.removeEventListener('zikron-template-changed', templateChanged);
    };
  });

  $effect(() => {
    if (
      !active ||
      loading ||
      loadingMore ||
      busy ||
      listFailed ||
      loadMoreFailed ||
      !rows.length ||
      !hasMore
    )
      return;
    if (selectionCount === 1 && !singleId) void tick().then(loadMore);
    else if ((!mobileDetail || listScroll?.clientHeight) && !showFilters && listScroll)
      void tick().then(checkLoadMore);
  });
  $effect(() => {
    if (reviewEditId) return;
    if (active)
      untrack(() => {
        if (!busy) void refreshBrowse();
      });
    else {
      columnMenuOpen = false;
      closeCardMenu();
      cancelColumnMove();
    }
  });
  $effect(() => {
    if (!active || !compactEditor || mobileDetail) {
      showFilters = false;
      searchOpen = false;
    }
  });

  $effect(() => {
    const viewport = window.visualViewport;
    if (!active || !compactEditor || !editing || !viewport) {
      keyboardInset = 0;
      return;
    }
    const updateInset = () => {
      keyboardInset = Math.max(0, window.innerHeight - viewport.height - viewport.offsetTop);
    };
    updateInset();
    viewport.addEventListener('resize', updateInset);
    viewport.addEventListener('scroll', updateInset);
    return () => {
      viewport.removeEventListener('resize', updateInset);
      viewport.removeEventListener('scroll', updateInset);
    };
  });
  $effect(() => {
    if (columnPreferencesReady && !drag) {
      writeStored(localStorage, preferenceKey, {
        enabled: enabledColumns,
        widths: $state.snapshot(customWidths),
        order: columnOrder
      });
    }
  });
</script>

<svelte:window
  bind:innerWidth={viewportWidth}
  onresize={() => {
    checkLoadMore();
    closeCardMenu();
  }}
  onscroll={closeCardMenu}
  onkeydown={browseWindowKey}
  onpointerdown={closeOutsideColumnMenu}
  ontouchstart={closeOutsideColumnMenu}
  onfocusin={closeOutsideColumnMenu}
  onpointermove={trackColumnMove}
  onpointerup={finishColumnMove}
  onpointercancel={finishColumnMove}
  onblur={cancelColumnMove}
/>
{#if reviewEditId}
  <div class="browse-layout mobile-detail">
    <h1 class="sr-only">Edit review card</h1>
    {@render cardEditor()}
  </div>
{:else}
  <div class="sr-only" role="status">{reorderAnnouncement}</div>
  <p class="sr-only" id="browse-column-shortcuts">
    Use Alt and the arrow keys to move this column.
  </p>
  <div class="page-header browse-header" bind:clientHeight={headerHeight}>
    <h1 class="sr-only">Browse</h1>
    <form
      class="browse-search-bar"
      role="search"
      aria-label="Card search"
      hidden={compactEditor && !searchOpen}
      onsubmit={submitSearch}
    >
      {#if compactEditor}
        <Button
          type="button"
          variant="text"
          iconType="full"
          aria-label="Close search"
          onclick={closeSearch}
        >
          <Icon name="arrow_back" />
        </Button>
      {:else}
        <Button
          type="submit"
          variant="text"
          iconType="full"
          aria-label="Search"
          title="Search"
          disabled={busy}
        >
          <Icon name="search" size={24} />
        </Button>
      {/if}
      <input
        type="search"
        aria-label="Search cards"
        placeholder="Search cards"
        enterkeyhint="search"
        onkeydown={event => {
          if (compactEditor && event.key === 'Escape') {
            event.preventDefault();
            closeSearch();
          }
        }}
        bind:this={searchField}
        bind:value={searchInput}
        dir="auto"
      />
      {#if searchInput || appliedSearch}
        <Button
          type="button"
          variant="text"
          iconType="full"
          aria-label="Clear search"
          title="Clear search"
          disabled={busy}
          onclick={clearSearch}
        >
          <Icon name="close" size={24} />
        </Button>
      {/if}
      {#if compactEditor}
        <Button type="submit" variant="text" iconType="full" aria-label="Search" disabled={busy}>
          <Icon name="search" />
        </Button>
      {/if}
    </form>
    <div class="browse-summary" hidden={compactEditor && searchOpen}>
      <div class="browse-summary-status">
        <p class="browse-result-count" role="status">
          {#if loading && !rows.length}
            Loading cards…
          {:else if listFailed && !rows.length}
            Results unavailable
          {:else if compactEditor}
            <span>{selectionCount.toLocaleString()} selected</span>
            <small>{total.toLocaleString()} {total === 1 ? 'card' : 'cards'}</small>
          {:else}
            {selectionCount.toLocaleString()} of {total.toLocaleString()}
            {total === 1 ? 'card' : 'cards'} selected
          {/if}
        </p>
        {#if selectionCount > 1}
          <div class="browse-bulk-actions" role="group" aria-label="Actions for selected cards">
            <Button
              variant="text"
              iconType="left"
              title="Add tags to selected cards"
              aria-label="Add tags to selected cards"
              disabled={busy || loading || showFilters}
              onclick={() => {
                bulkTags = '';
                void openCardDialog('bulk-tags');
              }}
              ><Icon name="label" size={20} /><span class="browse-bulk-label">Add tags</span
              ></Button
            >
            <Button
              variant="text"
              iconType="left"
              style="--m3c-primary: var(--m3c-error)"
              title="Delete selected cards"
              aria-label="Delete selected cards"
              disabled={busy || loading || showFilters}
              onclick={prepareBulkDeletion}
              ><Icon name="delete" size={20} /><span class="browse-bulk-label">Delete</span></Button
            >
          </div>
        {/if}
      </div>
      <div class="browse-summary-actions">
        {#if compactEditor}
          <div bind:this={searchTrigger} class:active-action={!!appliedSearch}>
            <Button
              variant="text"
              iconType="full"
              aria-label={appliedSearch ? 'Search cards: ' + appliedSearch : 'Search cards'}
              title="Search cards"
              onclick={openSearch}
            >
              <Icon name="search" />
            </Button>
          </div>
          <div class:active-action={filter.kind !== 'all'}>
            <Button
              variant="text"
              iconType="full"
              aria-label="Filters"
              title="Filters"
              aria-haspopup="dialog"
              aria-expanded={showFilters}
              aria-controls="browse-filter-dialog"
              onclick={() => (showFilters = true)}
            >
              <Icon name="filter_list" />
            </Button>
          </div>
        {/if}
        <div class="browse-column-picker" bind:this={columnPicker}>
          <Button
            variant={compactEditor ? 'text' : 'outlined'}
            iconType={compactEditor ? 'full' : 'left'}
            aria-label="Choose columns"
            title="Choose columns"
            aria-haspopup="menu"
            aria-expanded={columnMenuOpen}
            aria-controls={columnMenuOpen ? 'browse-column-menu' : undefined}
            disabled={showFilters}
            onkeydown={columnPickerKey}
            onclick={() => toggleColumnMenu()}
          >
            <Icon name="view_column" size={compactEditor ? 24 : 20} />
            {#if !compactEditor}Columns{/if}
          </Button>
          {#if columnMenuOpen}
            <div
              class="browse-column-menu"
              id="browse-column-menu"
              role="menu"
              aria-label="Visible columns"
              tabindex="-1"
              bind:this={columnMenu}
              onkeydown={columnMenuKey}
            >
              <Menu>
                {#each pickerColumns as column (column.key)}
                  {@const enabled = enabledColumns.includes(column.key)}
                  <button
                    type="button"
                    class="browse-column-option m3-layer"
                    role="menuitemcheckbox"
                    aria-checked={enabled}
                    tabindex="-1"
                    disabled={enabled && enabledColumns.length === 1}
                    onclick={() => toggleColumn(column.key)}
                  >
                    <Icon name={enabled ? 'check_box' : 'check_box_outline_blank'} size={22} />
                    {column.label}
                  </button>
                {/each}
              </Menu>
            </div>
          {/if}
        </div>
        {#if !compactEditor}
          <Button
            iconType="left"
            onclick={() => openCardDialog('add')}
            disabled={busy || !decks.length || !templates.length}
          >
            <Icon name="add" size={20} /> Add card
          </Button>
        {/if}
      </div>
    </div>
  </div>
  <div
    class="browse-layout"
    class:mobile-detail={mobileDetail && selectionCount === 1}
    style:--browse-header-height={headerHeight + 'px'}
  >
    {#if compactEditor}
      <Dialog
        id="browse-filter-dialog"
        headline="Filters"
        aria-label="Card filters"
        bind:open={showFilters}
        onclose={() => (showFilters = false)}
      >
        <div class="browse-filters">{@render filterOptions()}</div>
        {#snippet buttons()}
          <Button variant="text" onclick={() => (showFilters = false)}>Cancel</Button>
        {/snippet}
      </Dialog>
    {:else}
      <aside class="workspace-side-panel browse-filters" aria-label="Card filters">
        <h2 class="filter-title"><Icon name="filter_list" size={24} /> Filters</h2>
        {@render filterOptions()}
      </aside>
    {/if}
    <div class="browse-main">
      <section class="browse-list" class:expanded={selectionCount !== 1} aria-label="Cards">
        <div
          class="browse-table-scroll"
          bind:this={listScroll}
          bind:clientWidth={tableViewportWidth}
          onscroll={checkLoadMore}
        >
          <table
            aria-label="Card list"
            aria-busy={loading}
            class:reordering={movingColumn !== null}
            style:width={tableWidth + tableFillWidth + 'px'}
          >
            <colgroup>
              <col style:width={selectionWidth + 'px'} />
              {#each visibleColumns as column (column.key)}
                <col style:width={columnWidth(column) + 'px'} />
              {/each}
              {#if tableFillWidth > 0}<col style:width={tableFillWidth + 'px'} />{/if}
            </colgroup>
            <thead
              ><tr>
                <th class="selection-cell" scope="col">
                  <label
                    ><Checkbox
                      ><input
                        type="checkbox"
                        aria-label="Select all matching cards"
                        checked={allChecked}
                        {@attach (node: HTMLInputElement) => {
                          $effect(() => {
                            node.indeterminate = selectionCount > 0 && !allChecked;
                          });
                        }}
                        disabled={!rows.length || loading || busy || total === 1}
                        onchange={e => checkAll(e.currentTarget)}
                      /></Checkbox
                    ></label
                  >
                </th>
                {#each visibleColumns as column (column.key)}
                  <th
                    class="browse-data-header"
                    scope="col"
                    data-column-key={column.key}
                    class:moving={movingColumn === column.key}
                    class:drop-before={columnDrop?.target === column.key && columnDrop.before}
                    class:drop-after={columnDrop?.target === column.key && !columnDrop.before}
                    aria-sort={sort === column.key
                      ? direction === 'asc'
                        ? 'ascending'
                        : 'descending'
                      : undefined}
                    onpointerdown={event => startColumnMove(event, column.key)}
                    onlostpointercapture={finishColumnMove}
                  >
                    {#if column.sortable !== false}
                      <button
                        class="browse-sort-button m3-layer"
                        title={column.label}
                        onclick={event => clickColumnSort(event, column.key)}
                      >
                        <span>{column.label}</span>
                        {#if sort === column.key}<Icon
                            name={direction === 'asc' ? 'arrow_upward' : 'arrow_downward'}
                            size={20}
                          />{/if}
                      </button>
                    {:else}
                      <span class="browse-column-heading" title={column.label}>{column.label}</span>
                    {/if}
                    <!-- svelte-ignore a11y_no_noninteractive_tabindex, a11y_no_noninteractive_element_interactions (The focusable separator doubles as the keyboard resize control.) -->
                    <div
                      class="browse-column-resizer"
                      role="separator"
                      tabindex="0"
                      aria-orientation="vertical"
                      aria-label={'Resize ' + column.label}
                      aria-describedby="browse-column-shortcuts"
                      aria-keyshortcuts="ArrowLeft ArrowRight Alt+ArrowLeft Alt+ArrowRight"
                      aria-valuemin={minimumColumnWidth}
                      aria-valuemax={maximumColumnWidth}
                      aria-valuenow={columnWidth(column)}
                      aria-valuetext={columnWidth(column) + ' pixels'}
                      onpointerdown={event => startResize(event, column)}
                      onpointermove={moveResize}
                      onpointerup={endResize}
                      onpointercancel={endResize}
                      onlostpointercapture={endResize}
                      onkeydown={event => columnHandleKey(event, column)}
                    ></div>
                  </th>
                {/each}
                {#if tableFillWidth > 0}<th class="browse-table-fill" aria-hidden="true"></th>{/if}
              </tr></thead
            >
            <tbody
              >{#each rows as row, index (row.id)}
                <tr
                  tabindex={tabStop === row.id ? 0 : -1}
                  aria-selected={isSelected(row.id)}
                  data-current={singleId === row.id}
                  class:checked={isSelected(row.id)}
                  onclick={event => rowClick(event, index)}
                  onkeydown={e => rowKey(e, index)}
                >
                  <td class="selection-cell"
                    ><label
                      ><Checkbox
                        ><input
                          type="checkbox"
                          aria-label={'Select ' + (row.sortField || 'untitled card')}
                          checked={isSelected(row.id)}
                          disabled={busy || loading}
                          onchange={e => checkRow(row.id, e.currentTarget)}
                        /></Checkbox
                      ></label
                    ></td
                  >
                  {#each visibleColumns as column (column.key)}
                    {@const text = columnText(row, column.key)}
                    <td title={text}><bdi>{text}</bdi></td>
                  {/each}
                  {#if tableFillWidth > 0}<td class="browse-table-fill" aria-hidden="true"
                    ></td>{/if}
                </tr>
              {/each}</tbody
            >
          </table>
          {#if !rows.length}<p class="browse-empty">
              {loading
                ? 'Loading cards…'
                : listFailed
                  ? 'Could not load cards.'
                  : 'No cards match this filter.'}
            </p>{/if}
          {#if loadingMore || listFailed || loadMoreFailed}
            <div class="browse-list-status" role="status">
              {#if loadingMore}Loading more cards…
              {:else if listFailed}<Button variant="text" onclick={retryList}
                  >Retry loading cards</Button
                >
              {:else if loadMoreFailed}<Button variant="text" onclick={loadMore}
                  >Retry loading more</Button
                >{/if}
            </div>
          {/if}
        </div>
        {#if compactEditor}
          <div class="browse-add-fab">
            <FAB
              color="primary-container"
              icon={materialIcon('add')}
              aria-label="Add card"
              title="Add card"
              onclick={() => openCardDialog('add')}
              disabled={busy || !decks.length || !templates.length}
            />
          </div>
        {/if}
      </section>
      {#if selectionCount === 1}{@render cardEditor()}{/if}
    </div>
  </div>
{/if}

{#snippet filterOptions()}
  <ul class="filter-grid" role="list">
    <li>
      <Chip
        variant="general"
        selected={filter.kind === 'all'}
        aria-pressed={filter.kind === 'all'}
        onclick={() => setFilter('all')}>All Cards</Chip
      >
    </li>
  </ul>
  {#each filterGroups as group}
    <details open>
      <summary class="m3-layer"
        ><Icon name={group.icon} />{group.title}<span class="filter-expand"
          ><Icon name="expand_more" /></span
        ></summary
      >
      <ul class="filter-grid" role="list">
        {#if group.kind === 'tag'}
          <li>
            <Chip
              variant="general"
              icon={materialIcon('label_off')}
              selected={filter.kind === 'untagged'}
              aria-pressed={filter.kind === 'untagged'}
              onclick={() => setFilter('untagged')}>Untagged</Chip
            >
          </li>
        {/if}
        {#each group.items as item (item.id)}
          {@const chosen = filter.kind === group.kind && filter.value === item.id}
          {@const icon =
            group.kind === 'tag'
              ? 'label'
              : group.kind === 'reviewPhase'
                ? phases.find(phase => phase.id === item.id)?.icon
                : undefined}
          <li>
            <Chip
              variant="general"
              icon={icon ? materialIcon(icon) : undefined}
              selected={chosen}
              aria-pressed={chosen}
              onclick={() => setFilter(group.kind, item.id)}>{item.name || '(empty tag)'}</Chip
            >
          </li>
        {/each}
      </ul>
    </details>
  {/each}
{/snippet}

{#snippet templateLabel()}
  <span class="browse-template-label muted">
    {#if selectedTemplate}Template: <bdi>{selectedTemplate.name}</bdi>
    {:else if detailLoading}Loading…
    {:else if !selected}Select a card{/if}
  </span>
{/snippet}

{#snippet cardEditor()}
  <section
    class="browse-editor"
    class:has-card-fab={compactEditor && !!selected}
    style:--browse-keyboard-inset={keyboardInset + 'px'}
    aria-label="Card fields"
    aria-busy={detailLoading}
  >
    <header class="browse-toolbar editor-header">
      {#if compactEditor}
        {#if editing || reviewEditId}
          <Button
            id={reviewEditId ? 'cancel-review-edit' : undefined}
            variant="text"
            iconType="full"
            aria-label="Cancel editing"
            title="Cancel editing"
            disabled={busy}
            onclick={cancel}
          >
            <Icon name="close" size={24} />
          </Button>
        {:else}
          <Button
            variant="text"
            iconType="full"
            aria-label="Back to card list"
            title="Back to card list"
            onclick={backToCardList}
          >
            <Icon name="arrow_back" size={24} />
          </Button>
        {/if}
      {:else}
        {@render templateLabel()}
      {/if}
      <div class="browse-tools">
        {#if !reviewEditId}
          <Button
            variant={compactEditor ? 'text' : 'outlined'}
            iconType={compactEditor ? 'full' : 'left'}
            title="Preview card"
            aria-label="Preview card"
            disabled={!selected || busy}
            onclick={() => openCardDialog('preview')}
          >
            <Icon name="visibility" size={compactEditor ? 24 : 20} />
            {#if !compactEditor}Preview{/if}
          </Button>
        {/if}
        {#if !compactEditor}
          {#if editing || reviewEditId}
            <Button
              id={reviewEditId ? 'cancel-review-edit' : undefined}
              variant="text"
              aria-label="Cancel editing"
              title="Cancel editing"
              disabled={busy}
              onclick={cancel}>Cancel</Button
            >
          {/if}
          {#if !reviewEditId || selected}
            {@const editLabel = editing ? 'Save card' : 'Edit card'}
            <Button
              variant={editing ? 'filled' : 'tonal'}
              iconType="left"
              title={editLabel}
              aria-label={editLabel}
              disabled={!selected || busy || (editing && !dirty)}
              onclick={editOrSave}
            >
              <Icon name={editing ? 'save' : 'edit'} size={20} />
              {editing ? 'Save' : 'Edit'}
            </Button>
          {/if}
        {/if}
        {#if !reviewEditId}
          <Button
            id="browse-card-options"
            type="button"
            variant="text"
            iconType="full"
            style="--m3c-primary: var(--m3c-on-surface-variant)"
            title="More card actions"
            aria-label="More card actions"
            disabled={!selected || busy}
            popovertarget="browse-card-menu"
          >
            <Icon name="more_vert" size={22} />
          </Button>
          <div
            class="browse-card-menu action-menu"
            id="browse-card-menu"
            bind:this={cardMenu}
            popover="auto"
            role="group"
            aria-label="Card actions"
            tabindex="-1"
            onbeforetoggle={event => {
              if (event.newState === 'open') event.currentTarget.style.visibility = 'hidden';
            }}
            ontoggle={positionCardMenu}
          >
            <Menu>
              <MenuItem
                icon={materialIcon('cards_stack')}
                disabled={!selected || busy || dirty}
                onclick={openChangeDeck}>Change deck</MenuItem
              >
              <MenuItem icon={materialIcon('calendar_clock')} disabled onclick={() => {}}
                >Schedule manually</MenuItem
              >
              <MenuItem icon={materialIcon('school')} disabled onclick={() => {}}
                >Grade now</MenuItem
              >
              <div class="danger-menu-item">
                <MenuItem
                  icon={materialIcon('delete')}
                  disabled={!selected || busy || dirty}
                  onclick={deleteFromCardMenu}>Delete</MenuItem
                >
              </div>
            </Menu>
          </div>
        {/if}
      </div>
    </header>
    <div class="browse-fields">
      {#if compactEditor}{@render templateLabel()}{/if}
      {#if detailFailed && !selected}
        <div class="browse-empty">
          <p>Could not load this card.</p>
          <Button variant="text" onclick={() => loadDetail(selectedId)}>Retry</Button>
        </div>
      {:else if selected}
        {#each definitions as field (field.id)}
          {@const inputId = (reviewEditId ? 'review-edit-' : 'edit-') + field.id}
          <div class="browse-field">
            <div class="browse-field-box" class:editing>
              <label for={inputId} title={field.name}>{field.name}</label>
              <div class="browse-field-content" dir="auto">
                {@html sanitize(selected.fields[field.id] ?? '')}
              </div>
              <textarea
                class="browse-field-source"
                id={inputId}
                dir="auto"
                readonly={!editing}
                disabled={busy}
                tabindex={editing ? 0 : -1}
                value={fields[field.id] ?? ''}
                placeholder="Edit HTML content"
                oninput={e => (fields[field.id] = e.currentTarget.value)}
                rows="3"
              ></textarea>
            </div>
          </div>
        {/each}
        <section class="browse-tags-section" aria-label="Card tags">
          <h3>Tags</h3>
          {#if editing}
            <form
              class="tag-input-row"
              onsubmit={event => {
                event.preventDefault();
                addTag();
              }}
            >
              <TextFieldOutlined label="Tag name" bind:value={newTag} disabled={busy} />
              <Button variant="text" type="submit" disabled={busy || !newTag.trim()}>Add</Button>
            </form>
          {/if}
          <div class="browse-tags">
            {#each editing ? draftTags : selected.tags as tag (tag)}
              {#if editing}
                <Chip
                  variant="input"
                  trailingIcon={materialIcon('close')}
                  disabled={busy}
                  onclick={() => (draftTags = draftTags.filter(value => value !== tag))}
                  aria-label={'Remove tag ' + tag}
                  title={'Remove tag ' + tag}><bdi>{tag || '(empty tag)'}</bdi></Chip
                >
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
    {#if showCardFab}
      <div class="browse-card-fab">
        <FAB
          color="primary-container"
          icon={materialIcon(editing ? 'save' : 'edit')}
          text={editing ? 'Save' : 'Edit'}
          onclick={editOrSave}
        />
      </div>
    {/if}
  </section>
{/snippet}

{#if !reviewEditId}
  <Dialog
    id="browse-dialog"
    data-mode={modal}
    headline={dialogTitle}
    aria-label={dialogTitle}
    bind:open={dialogOpen}
    closedby="closerequest"
    oncancel={e => {
      if (busy) e.preventDefault();
    }}
    onclose={() => {
      modal = null;
      error = '';
      bulkDeletion = null;
    }}
  >
    {#if modal === 'delete'}<p>
        Delete “{selected?.sortField || 'Untitled card'}”? This permanently removes the card.
      </p>
    {:else if modal === 'bulk-delete'}
      <p>This permanently removes the selected cards and their review history.</p>
    {:else if modal === 'change-deck' && selected}
      <form
        id="browse-change-deck-form"
        class="form-stack"
        onsubmit={event => {
          event.preventDefault();
          void moveCard();
        }}
      >
        {#if moveDecks.length}
          <p>
            Current deck: <bdi>{moveDecks.find(deck => deck.id === selected?.deckId)?.name}</bdi>
          </p>
          <Dropdown
            label="Destination deck"
            options={moveDecks.map(deck => ({ text: deck.name, value: deck.id }))}
            bind:value={destinationDeckId}
            disabled={busy}
          />
        {:else if busy}
          <p role="status">Loading decks…</p>
        {/if}
      </form>
    {:else if modal === 'bulk-tags'}
      <form
        id="browse-bulk-tags-form"
        class="form-stack"
        onsubmit={e => {
          e.preventDefault();
          void addTagsToSelection();
        }}
      >
        <p>Add tags to {selectionCount.toLocaleString()} selected cards.</p>
        <TextFieldOutlined label="Tags (comma-separated)" bind:value={bulkTags} disabled={busy} />
      </form>
    {:else if modal === 'preview' && selected}
      <div class="preview-content">
        <CardPreview
          template={templates.find(template => template.id === selected?.templateId)}
          {fields}
          {revealed}
        />
      </div>
    {:else if modal === 'add'}
      <form
        id="browse-add-form"
        class="form-stack"
        onsubmit={e => {
          e.preventDefault();
          void addCard();
        }}
      >
        <SelectOutlined
          label="Deck"
          width="100%"
          options={decks.map(deck => ({ text: deck.name, value: deck.id }))}
          bind:value={newCardDeckId}
          disabled={busy}
        />
        <SelectOutlined
          label="Template"
          width="100%"
          options={templates.map(template => ({ text: template.name, value: template.id }))}
          bind:value={newCardTemplateId}
          disabled={busy}
          onchange={() => (newCardFields = {})}
        />
        {#each newCardDefinitions as field (field.id)}
          <TextFieldOutlinedMultiline
            label={field.name}
            dir="auto"
            value={newCardFields[field.id] ?? ''}
            oninput={e => (newCardFields[field.id] = e.currentTarget.value)}
            disabled={busy}
            rows={compactEditor ? 1 : 3}
          />
        {/each}
        <TextFieldOutlined
          label="Tags (comma-separated)"
          bind:value={newCardTags}
          disabled={busy}
        />
      </form>
    {/if}
    {#if error}<p class="form-error" role="alert">{error}</p>{/if}
    {#snippet buttons()}
      {#if modal !== 'preview' || !revealed}
        <Button
          id="cancel-card-delete"
          variant="text"
          type="button"
          disabled={busy}
          onclick={() => (dialogOpen = false)}>{modal === 'preview' ? 'Close' : 'Cancel'}</Button
        >
      {/if}
      {#if modal === 'delete'}
        <Button
          type="button"
          style="--m3c-primary: var(--m3c-error); --m3c-on-primary: var(--m3c-on-error)"
          disabled={busy}
          onclick={deleteCard}>Delete</Button
        >
      {:else if modal === 'bulk-delete'}
        <Button
          type="button"
          style="--m3c-primary: var(--m3c-error); --m3c-on-primary: var(--m3c-on-error)"
          disabled={busy}
          onclick={deleteSelection}>Delete</Button
        >
      {:else if modal === 'change-deck'}
        <Button
          type="submit"
          form="browse-change-deck-form"
          disabled={busy ||
            !moveDecks.some(deck => deck.id === destinationDeckId) ||
            destinationDeckId === selected?.deckId}>Move card</Button
        >
      {:else if modal === 'bulk-tags'}
        <Button
          type="submit"
          form="browse-bulk-tags-form"
          disabled={busy || !bulkTags.split(',').some(tag => tag.trim())}>Add tags</Button
        >
      {:else if modal === 'preview'}
        <Button
          id="preview-action"
          type="button"
          style="min-width: 128px;"
          aria-keyshortcuts="Space"
          onclick={advancePreview}>{revealed ? 'Close' : 'Show answer'}</Button
        >
      {:else if modal === 'add'}
        <Button
          type="submit"
          form="browse-add-form"
          disabled={busy || !newCardDeckId || !newCardTemplateId}>Add card</Button
        >
      {/if}
    {/snippet}
  </Dialog>
{/if}
