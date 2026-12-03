<script lang="ts">
  import { tick, untrack } from 'svelte';
  import { Button, Card, Checkbox, Dialog, ListItem, TextFieldOutlined, snackbar } from 'm3-svelte';
  import Icon from './Icon.svelte';
  import { request, type Template } from '../lib/api';

  let { active = false }: { active?: boolean } = $props();
  type ListedTemplate = Template & { cardCount: number };
  type DraftField = { key: string; id: string | null; name: string; front: boolean };
  type Confirmation = { kind: 'remove'; counts: Record<string, number>; fields: Template['fieldDefinitions'] }
    | { kind: 'delete'; type: ListedTemplate }
    | { kind: 'discard'; action: () => void }
    | { kind: 'duplicate'; type: ListedTemplate };
  let types = $state<ListedTemplate[]>([]);
  let typeId = $state('');
  let loading = $state(false);
  let busy = $state(false);
  let listError = $state('');
  let editError = $state('');
  let mobileDetail = $state(false);
  let draft = $state<{ original: ListedTemplate | null; name: string; fields: DraftField[]; sortKey: string } | null>(null);
  let confirmation = $state<Confirmation | null>(null);
  let dialogOpen = $state(false);
  let dialogError = $state('');
  let duplicateName = $state('');
  let moving = $state('');
  let over = $state<{ key: string; after: boolean } | null>(null);
  let announcement = $state('');
  let nextKey = 0;
  let loadVersion = 0;
  const selected = $derived(types.find(type => type.id === typeId));
  const title = $derived(confirmation?.kind === 'remove' ? 'Remove fields?'
    : confirmation?.kind === 'delete' ? 'Delete template?'
    : confirmation?.kind === 'duplicate' ? 'Duplicate template' : 'Discard changes?');
  const namedFields = $derived(draft?.fields.map(field => field.name.trim()).filter(Boolean) ?? []);
  const duplicateFieldNames = $derived(namedFields.length !== new Set(namedFields).size);
  const valid = $derived(!!draft?.name.trim() && !!namedFields.length
    && namedFields.length === draft.fields.length && !duplicateFieldNames);
  const countText = (count: number) => count.toLocaleString() + (count === 1 ? ' card' : ' cards');
  const message = (error: unknown) => error instanceof Error ? error.message : 'Something went wrong.';
  const path = (id: string) => '/api/templates/' + id;

  async function load(prefer = typeId) {
    const version = ++loadVersion;
    loading = true;
    listError = '';
    try {
      const loaded = await request<ListedTemplate[]>('/api/templates');
      if (version !== loadVersion) return;
      types = loaded;
      typeId = types.some(type => type.id === prefer) ? prefer : types[0]?.id ?? '';
    } catch (error) {
      if (version === loadVersion) listError = message(error);
    } finally {
      if (version === loadVersion) loading = false;
    }
  }

  $effect(() => {
    if (active) untrack(() => { if (!busy) void load(); });
  });

  function blankField(): DraftField {
    return { key: 'new-' + ++nextKey, id: null, name: '', front: false };
  }

  function beginEdit(type: ListedTemplate | null) {
    const fields = type ? type.fieldDefinitions.map(field => ({
      ...field, key: field.id, front: type.frontFieldIds.includes(field.id),
    })) : [blankField()];
    if (!type) fields[0].front = true;
    draft = { original: type, name: type?.name ?? '', fields, sortKey: type?.sortFieldId ?? fields[0]?.key ?? '' };
    mobileDetail = true;
    editError = '';
    void tick().then(() => document.getElementById('template-name')?.focus());
  }

  function draftPayload(current: NonNullable<typeof draft>) {
    return {
      name: current.name.trim(),
      fields: current.fields.map(({id, name}) => ({ id, name: name.trim() })),
      sortFieldPosition: current.fields.findIndex(field => field.key === current.sortKey),
      frontFieldPositions: current.fields.flatMap((field, position) => field.front ? [position] : []),
    };
  }

  function canLeave(action: () => void) {
    if (busy) return;
    if (draft) showDialog({ kind: 'discard', action });
    else action();
  }

  function selectType(id: string) {
    if (id === typeId && draft) return;
    canLeave(() => { typeId = id; mobileDetail = true; });
  }

  function addField() {
    if (!draft) return;
    const field = blankField();
    if (!draft.fields.length) draft.sortKey = field.key;
    draft.fields.push(field);
    void tick().then(() => document.getElementById('type-field-' + field.key)?.focus());
  }

  function removeField(field: DraftField) {
    if (!draft || draft.fields.length === 1) return;
    draft.fields = draft.fields.filter(item => item.key !== field.key);
    if (draft.sortKey === field.key) draft.sortKey = draft.fields[0].key;
  }

  function moveField(key: string, index: number) {
    if (!draft || busy || index < 0 || index >= draft.fields.length) return;
    const from = draft.fields.findIndex(field => field.key === key);
    if (from < 0 || from === index) return;
    const fields = [...draft.fields];
    const [field] = fields.splice(from, 1);
    fields.splice(index, 0, field);
    draft.fields = fields;
    announcement = (field.name || 'Field') + ' moved to position ' + (index + 1);
  }

  function dragField(event: DragEvent, key: string) {
    if (busy || !event.dataTransfer) return;
    event.dataTransfer.effectAllowed = 'move';
    event.dataTransfer.setData('text/plain', key);
    moving = key;
  }

  function dragOver(event: DragEvent, key: string, row: HTMLElement) {
    if (!moving || moving === key) { over = null; return; }
    event.preventDefault();
    const bounds = row.getBoundingClientRect();
    over = { key, after: event.clientY > bounds.top + bounds.height / 2 };
  }

  function dropField(event: DragEvent, key: string) {
    event.preventDefault();
    if (moving && over?.key === key && draft) {
      const from = draft.fields.findIndex(field => field.key === moving);
      const target = draft.fields.findIndex(field => field.key === key);
      moveField(moving, target + Number(over.after) - Number(from < target));
    }
    moving = ''; over = null;
  }

  function showDialog(next: Confirmation) {
    confirmation = next;
    dialogError = '';
    dialogOpen = true;
    void tick().then(() => document.getElementById(next.kind === 'duplicate'
      ? 'duplicate-type-name' : 'template-cancel')?.focus());
  }

  function closeDialog() { if (!busy) dialogOpen = false; }

  async function prepareSave(event: SubmitEvent) {
    event.preventDefault();
    if (!draft || !valid || busy) return;
    editError = '';
    const original = draft.original;
    const fields = original?.fieldDefinitions.filter(field => !draft?.fields.some(next => next.id === field.id)) ?? [];
    if (!original || !fields.length) { await save({}); return; }
    busy = true;
    try {
      const counts = await request<Record<string, number>>(path(original.id) + '/field-removal-preview', {
        revision: original.revision, fieldIds: fields.map(field => field.id),
      });
      showDialog({ kind: 'remove', counts, fields });
    } catch (error) {
      editError = message(error);
    } finally {
      busy = false;
    }
  }

  async function save(expectedFieldLoss: Record<string, number>) {
    if (!draft || busy) return;
    const original = draft.original;
    const payload = draftPayload(draft);
    busy = true;
    try {
      const saved = original
        ? await request<Template>(path(original.id), { ...payload, revision: original.revision, expectedFieldLoss }, 'PUT')
        : await request<Template>('/api/templates', payload);
      dialogOpen = false;
      draft = null;
      await load(saved.id);
      if (original) window.dispatchEvent(new CustomEvent('zikron-template-changed', { detail: { id: saved.id, deleted: false } }));
      snackbar(original ? 'Template saved' : 'Template created');
    } catch (error) {
      dialogOpen = false;
      editError = message(error);
    } finally {
      busy = false;
    }
  }

  async function confirmAction() {
    if (!confirmation || busy) return;
    const intent = confirmation;
    if (intent.kind === 'remove') { await save(intent.counts); return; }
    if (intent.kind === 'discard') {
      draft = null; editError = ''; dialogOpen = false;
      intent.action();
      return;
    }
    if (intent.kind === 'duplicate' && !duplicateName.trim()) return;
    busy = true;
    dialogError = '';
    try {
      if (intent.kind === 'duplicate') {
        const created = await request<Template>(path(intent.type.id) + '/duplicate', { name: duplicateName.trim() });
        await load(created.id);
        beginEdit(types.find(type => type.id === created.id) ?? { ...created, cardCount: 0 });
        snackbar('Template duplicated');
      } else {
        const {id, revision, cardCount} = intent.type;
        await request<void>(path(id), { revision, expectedCardCount: cardCount }, 'DELETE');
        window.dispatchEvent(new CustomEvent('zikron-template-changed', { detail: { id, deleted: true } }));
        mobileDetail = false;
        await load();
        snackbar(cardCount ? 'Template and ' + countText(cardCount) + ' deleted' : 'Template deleted');
      }
      dialogOpen = false;
    } catch (error) {
      if (intent.kind === 'delete') {
        dialogOpen = false;
        await load();
        snackbar(message(error), undefined, true);
      } else dialogError = message(error);
    } finally {
      busy = false;
    }
  }

  function browse(type: ListedTemplate) {
    window.dispatchEvent(new CustomEvent('zikron-browse-template', { detail: type.id }));
    location.hash = '/browse';
  }

  function duplicate(type: ListedTemplate) {
    duplicateName = type.name + ' copy';
    showDialog({ kind: 'duplicate', type });
  }
</script>

<h1 class="sr-only">Templates</h1>
<div class="type-manager" class:detail-open={mobileDetail}>
  <aside class="type-list" aria-label="Templates">
    <Card variant="outlined">
      <div class="type-list-header"><Button iconType="left" disabled={busy} onclick={() => canLeave(() => beginEdit(null))}>
        <Icon name="add" size={20}/> New template
      </Button></div>
      {#if listError}
        <p class="form-error" role="alert">{listError}</p>
        <Button variant="text" onclick={() => load()}>Retry</Button>
      {:else if loading && !types.length}
        <p class="muted" role="status">Loading templates…</p>
      {/if}
      <ul class="filter-list">
        {#each types as type (type.id)}
          <ListItem headline={type.name} supporting={countText(type.cardCount)}
            aria-current={type.id === typeId && (!draft || draft.original) ? 'true' : undefined}
            onclick={() => selectType(type.id)}>
            {#snippet leading()}<Icon name="list_alt" />{/snippet}
          </ListItem>
        {/each}
      </ul>
    </Card>
  </aside>

  <div class="type-detail">
    <div class="type-back">
      <Button variant="text" iconType="left" onclick={() => canLeave(() => { mobileDetail = false; })}>
        <Icon name="arrow_back" size={20}/> Templates
      </Button>
    </div>
    {#if selected || draft}
      <section aria-label="Fields">
        <Card variant="outlined">
          <div class="type-heading">
            <div>
              <h2>{draft && !draft.original ? 'New template' : draft?.original?.name ?? selected?.name}</h2>
              {#if selected?.builtIn && !draft}<p class="muted">Built-in template</p>{/if}
            </div>
            {#if selected && !draft}
              <div class="type-actions">
                <Button variant="text" disabled={busy} onclick={() => browse(selected!)}>View cards</Button>
                {#if selected.builtIn}
                  <Button variant="tonal" disabled={busy} onclick={() => duplicate(selected!)}>Duplicate</Button>
                {:else}
                  <Button variant="tonal" iconType="left" disabled={busy} onclick={() => beginEdit(selected!)}>
                    <Icon name="edit" size={18}/> Edit
                  </Button>
                  <Button variant="text" iconType="left" style="--m3c-primary: var(--m3c-error)"
                    disabled={busy || loading} onclick={() => showDialog({ kind: 'delete', type: selected! })}>
                    <Icon name="delete" size={18}/> Delete
                  </Button>
                {/if}
              </div>
            {/if}
          </div>
          <h3>Fields</h3>
          {#if draft}
            <form class="type-form" onsubmit={prepareSave}>
              <TextFieldOutlined id="template-name" label="Template name" aria-label="Template name" bind:value={draft.name} disabled={busy}/>
              <ol class="type-fields">
                {#each draft.fields as field, index (field.key)}
                  <li class:drop-before={over?.key === field.key && !over.after}
                    class:drop-after={over?.key === field.key && over.after}
                    ondragover={event => dragOver(event, field.key, event.currentTarget)}
                    ondrop={event => dropField(event, field.key)}>
                    <div class="type-field-row">
                      <div class="type-move" aria-hidden="true" draggable={!busy} title="Drag to reorder"
                        ondragstart={event => dragField(event, field.key)} ondragend={() => { moving = ''; over = null; }}>
                        <Icon name="drag_indicator" size={22}/>
                      </div>
                      <TextFieldOutlined id={'type-field-' + field.key} label={'Field ' + (index + 1)} aria-label={'Field ' + (index + 1)}
                        bind:value={field.name} disabled={busy}/>
                      <div class="type-field-actions">
                        <Button variant="text" iconType="full" type="button" aria-label={'Move field ' + (index + 1) + ' up'}
                          title="Move up" disabled={busy || index === 0} onclick={() => moveField(field.key, index - 1)}>
                          <Icon name="arrow_upward" size={18}/>
                        </Button>
                        <Button variant="text" iconType="full" type="button" aria-label={'Move field ' + (index + 1) + ' down'}
                          title="Move down" disabled={busy || index === (draft?.fields.length ?? 0) - 1} onclick={() => moveField(field.key, index + 1)}>
                          <Icon name="arrow_downward" size={18}/>
                        </Button>
                        <Button variant="text" iconType="full" type="button" aria-label={'Remove field ' + (index + 1)}
                          title="Remove field" disabled={busy || draft.fields.length === 1} onclick={() => removeField(field)}>
                          <Icon name="delete" size={18}/>
                        </Button>
                      </div>
                    </div>
                    <div class="type-field-settings">
                      <label><Checkbox><input type="checkbox" bind:checked={field.front} disabled={busy}/></Checkbox> Show on front</label>
                      <label><input type="radio" name="type-sort-field" value={field.key} bind:group={draft.sortKey} disabled={busy}/>
                        Sort field</label>
                    </div>
                  </li>
                {/each}
              </ol>
              <div class="sr-only" role="status">{announcement}</div>
              {#if !draft.fields.some(field => field.front)}<p class="muted">The first field appears on the front when none are selected.</p>{/if}
              {#if duplicateFieldNames}<p class="form-error" role="status">Field names must be unique within this template.</p>{/if}
              {#if editError}<p class="form-error" role="alert">{editError}</p>{/if}
              <div class="type-footer">
                <Button variant="text" type="button" iconType="left" disabled={busy} onclick={addField}><Icon name="add" size={20}/> Add field</Button>
                <div class="type-actions">
                  <Button variant="text" type="button" disabled={busy} onclick={() => { draft = null; editError = ''; }}>Cancel</Button>
                  <Button type="submit" disabled={!valid || busy}>Save changes</Button>
                </div>
              </div>
            </form>
          {:else if selected}
            {@const front = selected.frontFieldIds.length ? selected.frontFieldIds : [selected.fieldDefinitions[0]?.id]}
            <ul class="type-saved-fields">
              {#each selected.fieldDefinitions as field (field.id)}
                <li><span>{field.name}</span><small class="muted">
                  {[front.includes(field.id) && 'On front', field.id === selected.sortFieldId && 'Sort field'].filter(Boolean).join(' · ')}
                </small></li>
              {:else}
                <li class="muted">No fields</li>
              {/each}
            </ul>
          {/if}
        </Card>
      </section>
      <section aria-label="Layout"><Card variant="outlined"><h3>Layout</h3></Card></section>
    {/if}
  </div>
</div>

<Dialog id="template-dialog" headline={title} aria-label={title} bind:open={dialogOpen} closedby="closerequest"
  oncancel={event => { if (busy) event.preventDefault(); }}>
  {#if confirmation?.kind === 'delete'}
    <p>Delete “{confirmation.type.name}”?
      {#if confirmation.type.cardCount}
        This permanently deletes {countText(confirmation.type.cardCount)} across all decks and removes their review history.
      {/if}
    </p>
  {:else if confirmation?.kind === 'remove'}
    <p>Saving permanently removes these fields and their contents across all decks.</p>
    <ul>
      {#each confirmation.fields as field (field.id)}
        <li>{field.name} · {countText(confirmation.counts[field.id] ?? 0)} with content</li>
      {/each}
    </ul>
  {:else if confirmation?.kind === 'duplicate'}
    <form id="duplicate-type-form" onsubmit={event => { event.preventDefault(); void confirmAction(); }}>
      <TextFieldOutlined id="duplicate-type-name" label="New template name" aria-label="New template name" bind:value={duplicateName} disabled={busy}/>
    </form>
  {:else}
    <p>Discard the changes to this template?</p>
  {/if}
  {#if dialogError}<p class="form-error" role="alert">{dialogError}</p>{/if}
  {#snippet buttons()}
    <Button id="template-cancel" variant="text" disabled={busy} onclick={closeDialog}>Cancel</Button>
    {#if confirmation?.kind === 'duplicate'}
      <Button type="submit" form="duplicate-type-form" disabled={busy || !duplicateName.trim()}>Duplicate</Button>
    {:else}
      <Button disabled={busy} onclick={confirmAction}
        style="--m3c-primary: var(--m3c-error); --m3c-on-primary: var(--m3c-on-error)">
        {confirmation?.kind === 'remove' ? 'Remove fields and save' : confirmation?.kind === 'delete' ? 'Delete' : 'Discard'}
      </Button>
    {/if}
  {/snippet}
</Dialog>

<style>
  .type-manager { display: grid; grid-template-columns: minmax(210px, 264px) minmax(0, 1fr); gap: 20px; max-width: 1160px; margin-inline: auto; }
  .type-list { align-self: start; min-width: 0; }
  .type-list-header { margin-bottom: 12px; }
  .type-detail { min-width: 0; display: grid; gap: 16px; }
  .type-back { display: none; }
  .type-heading, .type-footer, .type-actions { display: flex; align-items: center; flex-wrap: wrap; gap: 8px; }
  .type-heading, .type-footer { justify-content: space-between; }
  .type-heading { margin-bottom: 20px; }
  h2, h3 { margin: 0; }
  .type-heading p { margin: 4px 0 0; }
  .type-form { display: grid; gap: 16px; margin-top: 16px; }
  .type-fields, .type-saved-fields { padding: 0; margin: 0; list-style: none; }
  .type-fields li, .type-saved-fields li { padding-block: 12px; border-bottom: 1px solid var(--m3c-outline-variant); }
  .type-fields li.drop-before { box-shadow: inset 0 2px var(--m3c-primary); }
  .type-fields li.drop-after { box-shadow: inset 0 -2px var(--m3c-primary); }
  .type-field-row { display: grid; grid-template-columns: auto minmax(0, 1fr) auto; gap: 8px; align-items: center; }
  .type-field-row > :global(.m3-container) { min-width: 0; }
  .type-move { cursor: grab; padding: 6px 0; color: var(--m3c-on-surface-variant); }
  .type-field-actions, .type-field-settings, .type-field-settings label { display: flex; align-items: center; }
  .type-field-settings { flex-wrap: wrap; gap: 8px 18px; padding: 8px 0 0 26px; font-size: .875rem; }
  .type-field-settings label { gap: 6px; cursor: pointer; }
  .type-field-settings input[type="radio"] { accent-color: var(--m3c-primary); inline-size: 18px; block-size: 18px; margin: 0 4px; cursor: inherit; }
  .type-saved-fields li { display: flex; flex-wrap: wrap; gap: 6px 16px; justify-content: space-between; overflow-wrap: anywhere; }
  .type-saved-fields li:last-child { border-bottom: 0; }
  @media (max-width: 780px) {
    .type-manager { display: block; }
    .type-detail, .detail-open .type-list { display: none; }
    .detail-open .type-detail { display: grid; }
    .type-back { display: block; }
  }
  @media (hover: none) { .type-move { visibility: hidden; } }
  @media (max-width: 440px) {
    .type-field-row { grid-template-columns: minmax(0, 1fr) auto; gap: 2px; }
    .type-move { display: none; }
    .type-field-settings { padding-inline-start: 0; }
  }
</style>
