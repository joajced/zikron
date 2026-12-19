<script lang="ts">
  import { tick, untrack } from 'svelte';
  import {
    Button,
    Card,
    Checkbox,
    Dialog,
    Divider,
    FAB,
    Menu,
    RadioAnim1,
    Tabs,
    TextFieldOutlined,
    snackbar
  } from 'm3-svelte';
  import Icon from './Icon.svelte';
  import TemplateLayout from './TemplateLayout.svelte';
  import { materialIcon } from '../lib/materialIcons';
  import { request, type Template } from '../lib/api';

  let { active = false }: { active?: boolean } = $props();
  type ListedTemplate = Template & { cardCount: number };
  type DraftField = { key: string; id: string | null; name: string; front: boolean };
  type Confirmation =
    | { kind: 'remove'; counts: Record<string, number>; fields: Template['fieldDefinitions'] }
    | { kind: 'create' }
    | { kind: 'delete'; type: ListedTemplate }
    | { kind: 'discard'; action?: () => void }
    | { kind: 'duplicate' | 'rename'; type: ListedTemplate }
    | { kind: 'add-field' | 'rename-field'; fieldKey?: string };

  const dialogTitles: Record<Confirmation['kind'], string> = {
    remove: 'Remove fields?',
    delete: 'Delete template?',
    create: 'New template',
    duplicate: 'Duplicate template',
    rename: 'Rename template',
    'add-field': 'Add field',
    'rename-field': 'Rename field',
    discard: 'Discard changes?'
  };
  let templates = $state<ListedTemplate[]>([]);
  let selectedTemplateId = $state('');
  let loading = $state(false);
  let busy = $state(false);
  let loadFailed = $state(false);
  let mobileDetail = $state(false);
  const sections = [
    { name: 'Fields', value: 'fields' },
    { name: 'Layout', value: 'layout' }
  ];
  let section = $state('fields');
  let viewportWidth = $state<number>();
  const compact = $derived(viewportWidth !== undefined && viewportWidth <= 1000);
  let layout = $state<ReturnType<typeof TemplateLayout>>();
  let draft = $state<{ original: ListedTemplate; fields: DraftField[]; sortKey: string } | null>(
    null
  );
  let confirmation = $state<Confirmation | null>(null);
  let dialogOpen = $state(false);
  let dialogError = $state('');
  let actionName = $state('');
  let manager: HTMLElement;
  let fieldKey = $state('');
  let moving = $state('');
  let over = $state<{ key: string; after: boolean } | null>(null);
  let announcement = $state('');
  let nextKey = 0;
  let loadVersion = 0;
  const selected = $derived(templates.find(template => template.id === selectedTemplateId));
  const templateName = $derived(draft?.original.name ?? selected?.name);
  const fields = $derived(
    draft?.fields ??
      selected?.fieldDefinitions.map((field, index) => ({
        ...field,
        key: field.id,
        front: selected.frontFieldIds.length
          ? selected.frontFieldIds.includes(field.id)
          : index === 0
      })) ??
      []
  );
  const selectedField = $derived(fields.find(field => field.key === fieldKey) ?? fields[0]);
  const sortKey = $derived(draft ? draft.sortKey : selected?.sortFieldId);
  const title = $derived(dialogTitles[confirmation?.kind ?? 'discard']);
  const fieldNaming = $derived(
    confirmation?.kind === 'add-field' || confirmation?.kind === 'rename-field'
  );
  const naming = $derived(
    fieldNaming ||
      confirmation?.kind === 'create' ||
      confirmation?.kind === 'duplicate' ||
      confirmation?.kind === 'rename'
  );
  const namedFields = $derived(draft?.fields.map(field => field.name.trim()).filter(Boolean) ?? []);
  const duplicateFieldNames = $derived(namedFields.length !== new Set(namedFields).size);
  const valid = $derived(
    !!draft &&
      !!namedFields.length &&
      namedFields.length === draft.fields.length &&
      !duplicateFieldNames
  );
  const countText = (count: number) => count.toLocaleString() + (count === 1 ? ' card' : ' cards');
  const message = (error: unknown) =>
    error instanceof Error ? error.message : 'Something went wrong.';
  const path = (id: string) => '/api/templates/' + id;

  function notifyError(error: unknown, retry?: () => void) {
    if (active) snackbar(message(error), retry ? { Retry: retry } : undefined, true, 8000);
  }

  async function load(prefer = selectedTemplateId) {
    const version = ++loadVersion;
    loading = true;
    loadFailed = false;
    try {
      const loaded = await request<ListedTemplate[]>('/api/templates');
      if (version !== loadVersion) return;
      templates = loaded;
      selectedTemplateId = templates.some(template => template.id === prefer)
        ? prefer
        : (templates[0]?.id ?? '');
    } catch (error) {
      if (version !== loadVersion) return;
      loadFailed = true;
      notifyError(error, () => {
        if (active) void load(prefer);
      });
    } finally {
      if (version === loadVersion) loading = false;
    }
  }

  $effect(() => {
    if (active)
      untrack(() => {
        if (!busy) void load();
      });
    else closeMenu();
  });

  function blankField(): DraftField {
    return { key: 'new-' + ++nextKey, id: null, name: '', front: false };
  }

  function beginEdit(type: ListedTemplate) {
    selectedTemplateId = type.id;
    const fields = type.fieldDefinitions.map(field => ({
      ...field,
      key: field.id,
      front: type.frontFieldIds.includes(field.id)
    }));
    fieldKey = fields.find(field => field.key === selectedField?.key)?.key ?? fields[0]?.key ?? '';
    draft = { original: type, fields, sortKey: type.sortFieldId ?? fields[0]?.key ?? '' };
    section = 'fields';
    mobileDetail = true;
    const focusTarget = compact ? 'field-select-' + fieldKey : 'fields-heading';
    void tick().then(() => document.getElementById(focusTarget)?.focus());
  }

  function editOrSaveFields() {
    if (section !== 'fields' || !selected) return;
    if (draft) void prepareSave();
    else beginEdit(selected);
  }

  function newTemplate() {
    actionName = '';
    showDialog({ kind: 'create' });
  }

  function draftPayload(current: NonNullable<typeof draft>) {
    return {
      name: current.original.name,
      fields: current.fields.map(({ id, name }) => ({ id, name: name.trim() })),
      sortFieldPosition: current.fields.findIndex(field => field.key === current.sortKey),
      frontFieldPositions: current.fields.flatMap((field, position) =>
        field.front ? [position] : []
      )
    };
  }

  const hasChanges = $derived.by(() => {
    if (!draft) return false;
    const original = draft.original;
    const payload = draftPayload(draft);
    return (
      payload.fields.length !== original.fieldDefinitions.length ||
      payload.fields.some((field, index) => {
        const previous = original.fieldDefinitions[index];
        return (
          field.id !== previous.id ||
          field.name !== previous.name ||
          payload.frontFieldPositions.includes(index) !==
            original.frontFieldIds.includes(previous.id) ||
          (payload.sortFieldPosition === index) !== (previous.id === original.sortFieldId)
        );
      })
    );
  });

  function leaveEditor(action?: () => void) {
    if (busy) return;
    if (hasChanges) {
      showDialog({ kind: 'discard', action });
      return;
    }
    draft = null;
    action?.();
  }

  function selectTemplate(id: string) {
    if (id === selectedTemplateId && draft) return;
    leaveEditor(() => {
      closeMenu();
      if (id !== selectedTemplateId) fieldKey = '';
      selectedTemplateId = id;
      section = 'fields';
      mobileDetail = true;
    });
  }

  function saveFieldName(name: string, fieldKey?: string) {
    if (!draft) return;
    if (draft.fields.some(field => field.key !== fieldKey && field.name.trim() === name)) {
      dialogError = 'Field names must be unique within this template.';
      return;
    }
    const field = draft.fields.find(field => field.key === fieldKey);
    if (field) field.name = name;
    else {
      const added = { ...blankField(), name };
      draft.fields.push(added);
      fieldKey = added.key;
    }
    dialogOpen = false;
  }

  function removeField(field: DraftField) {
    if (!draft || draft.fields.length <= 1) return;
    const index = draft.fields.findIndex(item => item.key === field.key);
    if (index < 0) return;
    const wasSelected = selectedField?.key === field.key;
    draft.fields.splice(index, 1);
    const nearest = draft.fields[Math.min(index, draft.fields.length - 1)];
    if (wasSelected) fieldKey = nearest.key;
    if (draft.sortKey === field.key) draft.sortKey = draft.fields[0].key;
    void tick().then(() => document.getElementById('field-select-' + nearest.key)?.focus());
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
    if (!moving || moving === key) {
      over = null;
      return;
    }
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
    moving = '';
    over = null;
  }

  function showDialog(next: Confirmation) {
    confirmation = next;
    dialogError = '';
    dialogOpen = true;
    void tick().then(() => {
      if (!naming) {
        document.getElementById('template-cancel')?.focus();
        return;
      }
      const input = document.querySelector<HTMLInputElement>('#template-name-form input');
      input?.focus();
      input?.select();
    });
  }

  function closeDialog() {
    if (!busy) dialogOpen = false;
  }

  async function prepareSave(event?: SubmitEvent) {
    event?.preventDefault();
    if (!draft || !valid || !hasChanges || busy) return;
    const original = draft.original;
    const fields = original.fieldDefinitions.filter(
      field => !draft?.fields.some(next => next.id === field.id)
    );
    if (!fields.length) {
      await save({});
      return;
    }
    busy = true;
    try {
      const counts = await request<Record<string, number>>(
        path(original.id) + '/field-removal-preview',
        {
          revision: original.revision,
          fieldIds: fields.map(field => field.id)
        }
      );
      showDialog({ kind: 'remove', counts, fields });
    } catch (error) {
      notifyError(error);
    } finally {
      busy = false;
    }
  }

  async function save(expectedFieldLoss: Record<string, number>) {
    if (!draft || busy) return;
    const original = draft.original;
    const payload = draftPayload(draft);
    const selectedPosition = draft.fields.findIndex(field => field.key === selectedField?.key);
    busy = true;
    try {
      const saved = await request<Template>(
        path(original.id),
        { ...payload, revision: original.revision, expectedFieldLoss },
        'PUT'
      );
      dialogOpen = false;
      draft = null;
      fieldKey = saved.fieldDefinitions[selectedPosition]?.id ?? '';
      await load(saved.id);
      window.dispatchEvent(
        new CustomEvent('zikron-template-changed', { detail: { id: saved.id, deleted: false } })
      );
      if (!loadFailed) snackbar('Template saved');
    } catch (error) {
      dialogOpen = false;
      notifyError(error);
    } finally {
      busy = false;
    }
  }

  async function confirmAction() {
    if (!confirmation || busy) return;
    const intent = confirmation;
    if (intent.kind === 'remove') {
      await save(intent.counts);
      return;
    }
    if (intent.kind === 'discard') {
      draft = null;
      dialogOpen = false;
      intent.action?.();
      return;
    }
    const name = actionName.trim();
    if (naming && !name) return;
    if (intent.kind === 'add-field' || intent.kind === 'rename-field') {
      saveFieldName(name, intent.fieldKey);
      return;
    }
    busy = true;
    dialogError = '';
    try {
      if (intent.kind === 'create') {
        const created = await request<Template>('/api/templates', {
          name,
          fields: [
            { id: null, name: 'Front' },
            { id: null, name: 'Back' }
          ],
          sortFieldPosition: 0,
          frontFieldPositions: [0]
        });
        templates = [...templates, { ...created, cardCount: 0 }];
        selectedTemplateId = created.id;
        fieldKey = created.fieldDefinitions[0]?.id ?? '';
        section = 'fields';
        mobileDetail = true;
        await load(created.id);
        snackbar('Template created');
      } else if (intent.kind === 'duplicate') {
        const created = await request<Template>(path(intent.type.id) + '/duplicate', { name });
        await load(created.id);
        section = 'fields';
        mobileDetail = true;
        if (!loadFailed) snackbar('Template duplicated');
      } else if (intent.kind === 'rename') {
        if (name !== intent.type.name) {
          const saved = await request<Template>(path(intent.type.id), { name }, 'PATCH');
          await load();
          window.dispatchEvent(
            new CustomEvent('zikron-template-changed', { detail: { id: saved.id, deleted: false } })
          );
          if (!loadFailed) snackbar('Template renamed');
        }
      } else if (intent.kind === 'delete') {
        const { id, revision, cardCount } = intent.type;
        await request<void>(path(id), { revision, expectedCardCount: cardCount }, 'DELETE');
        window.dispatchEvent(
          new CustomEvent('zikron-template-changed', { detail: { id, deleted: true } })
        );
        if (selectedTemplateId === id) mobileDetail = false;
        await load();
        if (!loadFailed)
          snackbar(
            cardCount ? 'Template and ' + countText(cardCount) + ' deleted' : 'Template deleted'
          );
      }
      dialogOpen = false;
    } catch (error) {
      if (intent.kind === 'create') {
        dialogError = message(error);
        return;
      }
      dialogOpen = false;
      if (intent.kind === 'delete') await load();
      const retry =
        intent.kind === 'rename' || intent.kind === 'duplicate'
          ? () => {
              if (!active || busy) return;
              actionName = name;
              showDialog(intent);
            }
          : undefined;
      notifyError(error, retry);
    } finally {
      busy = false;
    }
  }

  function browse(type: ListedTemplate) {
    window.dispatchEvent(new CustomEvent('zikron-browse-template', { detail: type.id }));
    location.hash = '/browse';
  }

  function nameTemplate(type: ListedTemplate, kind: 'duplicate' | 'rename') {
    actionName = kind === 'duplicate' ? type.name + ' copy' : type.name;
    showDialog({ kind, type });
  }

  function nameField(field?: DraftField) {
    actionName = field?.name ?? '';
    showDialog({ kind: field ? 'rename-field' : 'add-field', fieldKey: field?.key });
  }

  function closeMenu() {
    manager?.querySelector<HTMLElement>('.type-menu:popover-open')?.hidePopover();
  }

  function templateAction(action: () => void) {
    closeMenu();
    leaveEditor(action);
  }

  function fieldAction(action: () => void) {
    closeMenu();
    if (draft && !busy) action();
  }

  function hideUnpositionedMenu(event: ToggleEvent) {
    if (event.newState === 'open' && event.currentTarget instanceof HTMLElement) {
      event.currentTarget.style.removeProperty('visibility');
    }
  }

  function positionMenu(event: ToggleEvent, triggerId: string) {
    if (event.newState !== 'open') return;
    const menu = event.currentTarget as HTMLElement;
    const trigger = document.getElementById(triggerId);
    if (!trigger) return;
    const anchor = trigger.getBoundingClientRect();
    const left = Math.max(
      8,
      Math.min(
        anchor.right - menu.offsetWidth,
        document.documentElement.clientWidth - menu.offsetWidth - 8
      )
    );
    const top =
      anchor.bottom + menu.offsetHeight + 8 <= window.innerHeight
        ? anchor.bottom
        : Math.max(8, anchor.top - menu.offsetHeight);
    menu.style.left = left + 'px';
    menu.style.top = top + 'px';
    menu.style.visibility = 'visible';
    menu
      .querySelector<HTMLButtonElement>('[role="menuitem"]:not(:disabled)')
      ?.focus({ preventScroll: true });
  }

  function closeOutsideMenu(event: FocusEvent) {
    const menu = manager?.querySelector<HTMLElement>('.type-menu:popover-open');
    const target = event.target;
    if (
      menu &&
      target instanceof Element &&
      !menu.contains(target) &&
      target.getAttribute('popovertarget') !== menu.id
    ) {
      menu.hidePopover();
    }
  }

  function menuKeys(event: KeyboardEvent) {
    if (!['ArrowDown', 'ArrowUp', 'Home', 'End'].includes(event.key)) return;
    const menu = event.currentTarget as HTMLElement;
    const items = [...menu.querySelectorAll<HTMLButtonElement>('[role="menuitem"]:not(:disabled)')];
    const current = items.indexOf(document.activeElement as HTMLButtonElement);
    const step = event.key === 'ArrowUp' ? -1 : 1;
    const next =
      event.key === 'Home'
        ? 0
        : event.key === 'End'
          ? items.length - 1
          : (current + step + items.length) % items.length;
    event.preventDefault();
    items[next]?.focus({ preventScroll: true });
  }
</script>

<svelte:window
  bind:innerWidth={viewportWidth}
  onresize={closeMenu}
  onscroll={closeMenu}
  onfocusin={closeOutsideMenu}
/>

{#snippet templateMenu(type: ListedTemplate)}
  {@const triggerId = 'template-options-' + type.id}
  {@const menuId = 'template-menu-' + type.id}
  <Button
    id={triggerId}
    type="button"
    variant="text"
    iconType="full"
    aria-haspopup="menu"
    title={type.name + ' options'}
    aria-label={type.name + ' options'}
    disabled={busy || loading}
    popovertarget={menuId}
  >
    <Icon name="more_vert" size={20} />
  </Button>
  <div
    class="type-menu action-menu"
    id={menuId}
    popover="auto"
    role="menu"
    aria-label={type.name + ' options'}
    tabindex="-1"
    onbeforetoggle={hideUnpositionedMenu}
    ontoggle={event => positionMenu(event, triggerId)}
    onkeydown={menuKeys}
  >
    <Menu>
      <button
        class="type-menu-item m3-layer"
        type="button"
        role="menuitem"
        tabindex="-1"
        onclick={() => templateAction(() => nameTemplate(type, 'rename'))}
      >
        <Icon name="text_fields_alt" size={24} /> Rename
      </button>
      <button
        class="type-menu-item m3-layer"
        type="button"
        role="menuitem"
        tabindex="-1"
        onclick={() => templateAction(() => nameTemplate(type, 'duplicate'))}
      >
        <Icon name="content_copy" size={24} /> Duplicate
      </button>
      <button
        class="type-menu-item m3-layer"
        type="button"
        role="menuitem"
        tabindex="-1"
        onclick={() => templateAction(() => browse(type))}
      >
        <Icon name="cards_stack" size={24} /> View cards
      </button>
      {#if !type.builtIn}
        <Divider />
        <button
          class="type-menu-item m3-layer destructive"
          type="button"
          role="menuitem"
          tabindex="-1"
          onclick={() => templateAction(() => showDialog({ kind: 'delete', type }))}
        >
          <Icon name="delete" size={24} /> Delete
        </button>
      {/if}
    </Menu>
  </div>
{/snippet}

<h1 class="sr-only">Templates</h1>
<div class="type-manager" class:detail-open={mobileDetail} bind:this={manager}>
  <aside class="workspace-side-panel type-list" aria-label="Templates">
    <div class="type-create">
      <Button
        variant="filled"
        iconType="left"
        disabled={busy}
        onclick={() => leaveEditor(newTemplate)}
      >
        <Icon name="add" size={20} /> New template
      </Button>
    </div>
    <div class="type-mobile-create">
      <FAB
        color="primary-container"
        icon={materialIcon('add')}
        text="New template"
        disabled={busy}
        onclick={() => leaveEditor(newTemplate)}
      />
    </div>
    <div class="type-list-content" onscroll={closeMenu}>
      {#if loading && !templates.length}
        <p class="muted" role="status">Loading templates…</p>
      {/if}
      <ul class="type-entries">
        {#each templates as type (type.id)}
          {@const current = type.id === selectedTemplateId}
          <li class="type-entry" class:current>
            <button
              type="button"
              class="type-select"
              aria-current={current ? 'true' : undefined}
              disabled={busy}
              onclick={() => selectTemplate(type.id)}
            >
              <Icon name="list_alt" />
              <span
                ><span class="type-name">{type.name}</span><small>{countText(type.cardCount)}</small
                ></span
              >
              <span class="type-chevron" aria-hidden="true"
                ><Icon name="chevron_right" size={24} /></span
              >
            </button>
          </li>
        {/each}
      </ul>
    </div>
  </aside>

  <div class="type-detail">
    {#if selected}
      {@const type = selected}
      <header class="type-detail-header">
        {#if compact}
          <div class="type-back">
            {#if draft && section === 'fields'}
              <Button
                variant="text"
                iconType="full"
                aria-label="Cancel editing"
                title="Cancel editing"
                disabled={busy}
                onclick={() => leaveEditor()}
              >
                <Icon name="close" size={24} />
              </Button>
            {:else}
              <Button
                variant="text"
                iconType="full"
                aria-label="Back to templates"
                title="Back to templates"
                onclick={() =>
                  leaveEditor(() => {
                    mobileDetail = false;
                  })}
              >
                <Icon name="arrow_back" size={24} />
              </Button>
            {/if}
          </div>
        {/if}
        <h2 class="type-detail-name"><bdi>{templateName}</bdi></h2>
        <div class="type-header-menu">
          {#if compact}
            <Button
              variant="text"
              iconType="full"
              aria-label="Preview"
              title="Preview"
              onclick={event => layout?.openPreview(event)}
            >
              <Icon name="visibility" size={24} />
            </Button>
          {/if}
          {@render templateMenu(type)}
        </div>
      </header>
    {/if}
    {#if selected || draft}
      {#if compact}
        <div class="type-tabs" role="group" aria-label="Template sections">
          <Tabs items={sections} bind:tab={section} />
        </div>
      {/if}
      <section class="type-fields-panel" aria-label="Fields" hidden={compact && section !== 'fields'}>
        <Card variant="outlined">
          {#if !compact}
            <div class="type-heading editor-header">
              <h3 id="fields-heading" tabindex="-1">Fields</h3>
              <div class="type-actions">
                {#if draft}
                  <Button variant="text" type="button" disabled={busy} onclick={() => leaveEditor()}>
                    Cancel
                  </Button>
                  <Button
                    variant="filled"
                    type="submit"
                    form="template-fields-form"
                    iconType="left"
                    disabled={!valid || !hasChanges || busy}
                    ><Icon name="save" size={20} /> Save</Button
                  >
                {:else if selected}
                  <Button
                    variant="tonal"
                    iconType="left"
                    disabled={busy || loading}
                    onclick={() => beginEdit(selected!)}
                  >
                    <Icon name="edit" size={20} /> Edit fields
                  </Button>
                {/if}
              </div>
            </div>
          {/if}
          <form id="template-fields-form" class="type-form" onsubmit={prepareSave}>
            <div class="type-fields-split">
              <div class="type-field-list" onscroll={closeMenu}>
                <ol class="type-fields" role="list">
                  {#each fields as field, index (field.key)}
                    {@const name = field.name || 'Unnamed field'}
                    {@const current = selectedField?.key === field.key}
                    <li
                      class="type-field-row"
                      class:current
                      class:drop-before={over?.key === field.key && !over.after}
                      class:drop-after={over?.key === field.key && over.after}
                      ondragover={event => dragOver(event, field.key, event.currentTarget)}
                      ondrop={event => dropField(event, field.key)}
                    >
                      {#if draft}
                        <div
                          class="type-move"
                          aria-hidden="true"
                          draggable={!busy}
                          title="Drag to reorder"
                          ondragstart={event => dragField(event, field.key)}
                          ondragend={() => {
                            moving = '';
                            over = null;
                          }}
                        >
                          <Icon name="drag_indicator" size={20} />
                        </div>
                      {/if}
                      <button
                        type="button"
                        class="type-field-select"
                        id={'field-select-' + field.key}
                        aria-current={current ? 'true' : undefined}
                        onclick={() => {
                          fieldKey = field.key;
                        }}
                      >
                        <span class="type-field-name">{index + 1}: <bdi>{name}</bdi></span>
                      </button>
                      {#if draft}
                        <Button
                          type="button"
                          variant="text"
                          size="xs"
                          iconType="full"
                          title="Move up"
                          aria-label={'Move ' + name + ' up'}
                          disabled={busy || index === 0}
                          onclick={() => moveField(field.key, index - 1)}
                        >
                          <Icon name="arrow_upward" size={18} />
                        </Button>
                        <Button
                          type="button"
                          variant="text"
                          size="xs"
                          iconType="full"
                          title="Move down"
                          aria-label={'Move ' + name + ' down'}
                          disabled={busy || index === fields.length - 1}
                          onclick={() => moveField(field.key, index + 1)}
                        >
                          <Icon name="arrow_downward" size={18} />
                        </Button>
                        <Button
                          id={'field-options-' + field.key}
                          type="button"
                          variant="text"
                          iconType="full"
                          aria-haspopup="menu"
                          title={name + ' field actions'}
                          aria-label={name + ' field actions'}
                          disabled={busy}
                          popovertarget={'field-menu-' + field.key}
                        >
                          <Icon name="more_vert" size={20} />
                        </Button>
                        <div
                          class="type-menu action-menu"
                          id={'field-menu-' + field.key}
                          popover="auto"
                          role="menu"
                          aria-label={name + ' field actions'}
                          tabindex="-1"
                          onbeforetoggle={hideUnpositionedMenu}
                          ontoggle={event => positionMenu(event, 'field-options-' + field.key)}
                          onkeydown={menuKeys}
                        >
                          <Menu>
                            <button
                              class="type-menu-item m3-layer"
                              type="button"
                              role="menuitem"
                              tabindex="-1"
                              onclick={() => fieldAction(() => nameField(field))}
                            >
                              <Icon name="text_fields_alt" size={24} /> Rename
                            </button>
                            <button
                              class="type-menu-item m3-layer"
                              type="button"
                              role="menuitem"
                              tabindex="-1"
                              disabled
                            >
                              <Icon name="swap_vert" size={24} /> Reposition
                            </button>
                            <Divider />
                            <button
                              class="type-menu-item m3-layer destructive"
                              type="button"
                              role="menuitem"
                              tabindex="-1"
                              disabled={fields.length <= 1}
                              onclick={() => fieldAction(() => removeField(field))}
                            >
                              <Icon name="delete" size={24} /> Delete
                            </button>
                          </Menu>
                        </div>
                      {/if}
                    </li>
                  {:else}
                    <li class="muted">No fields</li>
                  {/each}
                </ol>
                {#if draft}
                  <div class="type-add-field">
                    <Button
                      variant="text"
                      type="button"
                      iconType="left"
                      disabled={busy}
                      onclick={() => nameField()}><Icon name="add" size={20} /> Add field</Button
                    >
                  </div>
                {/if}
              </div>
              <section
                class="type-field-settings"
                aria-labelledby="field-options-heading"
                onscroll={closeMenu}
              >
                <h3 id="field-options-heading">Options</h3>
                {#if selectedField}
                  <label
                    ><Checkbox
                      ><input
                        type="checkbox"
                        checked={selectedField.front}
                        disabled={!draft || busy}
                        onchange={event => {
                          if (draft && selectedField)
                            selectedField.front = event.currentTarget.checked;
                        }}
                      />
                    </Checkbox> Show on front</label
                  >
                  <label
                    ><RadioAnim1
                      ><input
                        type="radio"
                        name="type-sort-field"
                        checked={sortKey === selectedField.key}
                        disabled={!draft || busy}
                        onchange={() => {
                          if (draft && selectedField) draft.sortKey = selectedField.key;
                        }}
                      />
                    </RadioAnim1> Sort field</label
                  >
                {/if}
              </section>
            </div>
            {#if draft}
              <div class="sr-only" role="status">{announcement}</div>
              {#if !draft.fields.some(field => field.front)}<p class="type-field-hint muted">
                  The first field appears on the front when none are selected.
                </p>{/if}
              {#if duplicateFieldNames}<p class="form-error" role="status">
                  Field names must be unique within this template.
                </p>{/if}
            {/if}
          </form>
        </Card>
      </section>
      {#if selected}
        {#key selected.id}
          <TemplateLayout
            bind:this={layout}
            template={selected}
            visible={active && (!compact || mobileDetail)}
            showPanel={!compact || section === 'layout'}
            {compact}
          />
        {/key}
        {#if compact && mobileDetail}
          {@const editing = section === 'fields' && !!draft}
          <div class="type-edit-fab">
            <FAB
              color="primary-container"
              icon={materialIcon(editing ? 'save' : 'edit')}
              text={section === 'layout' ? 'Edit layout' : editing ? 'Save' : 'Edit fields'}
              disabled={section === 'layout' || busy || (editing ? !valid || !hasChanges : loading)}
              onclick={editOrSaveFields}
            />
          </div>
        {/if}
      {/if}
    {/if}
  </div>
</div>

<Dialog
  id="template-dialog"
  headline={title}
  aria-label={title}
  bind:open={dialogOpen}
  closedby="closerequest"
  oncancel={event => {
    if (busy) event.preventDefault();
  }}
>
  {#if confirmation?.kind === 'delete'}
    <p>
      Delete “{confirmation.type.name}”?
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
  {:else if naming}
    <form
      id="template-name-form"
      onsubmit={event => {
        event.preventDefault();
        void confirmAction();
      }}
    >
      <TextFieldOutlined
        label={fieldNaming ? 'Field name' : 'Template name'}
        bind:value={actionName}
        disabled={busy}
        oninput={() => {
          dialogError = '';
        }}
      />
    </form>
  {:else}
    <p>Discard the changes to this template?</p>
  {/if}
  {#if dialogError}<p class="form-error" role="alert">{dialogError}</p>{/if}
  {#snippet buttons()}
    <Button id="template-cancel" variant="text" disabled={busy} onclick={closeDialog}>
      {confirmation?.kind === 'discard' ? 'Keep editing' : 'Cancel'}
    </Button>
    {#if naming}
      <Button type="submit" form="template-name-form" disabled={busy || !actionName.trim()}>
        {confirmation?.kind === 'create'
          ? 'Create'
          : confirmation?.kind === 'duplicate'
            ? 'Duplicate'
            : confirmation?.kind === 'add-field'
              ? 'Add field'
              : 'Rename'}
      </Button>
    {:else}
      <Button
        disabled={busy}
        onclick={confirmAction}
        style="--m3c-primary: var(--m3c-error); --m3c-on-primary: var(--m3c-on-error)"
      >
        {confirmation?.kind === 'remove'
          ? 'Remove fields and save'
          : confirmation?.kind === 'delete'
            ? 'Delete'
            : 'Discard'}
      </Button>
    {/if}
  {/snippet}
</Dialog>

<style>
  .type-list {
    display: flex;
    flex-direction: column;
    overflow: hidden;
  }
  .type-create {
    flex: none;
    margin: 0 8px 12px;
  }
  .type-list-content {
    overflow: auto;
  }
  .type-entries {
    padding: 0;
    margin: 0;
    list-style: none;
  }
  .type-entry {
    border-radius: 28px;
  }
  .type-entry.current {
    background: var(--m3c-primary-container);
    color: var(--m3c-on-primary-container);
  }
  @media (hover: hover) {
    .type-entry:not(.current):has(.type-select:enabled:hover) {
      background: color-mix(in srgb, currentColor 8%, transparent);
    }
  }
  .type-select {
    display: flex;
    gap: 12px;
    align-items: center;
    width: 100%;
    min-height: 56px;
    padding: 8px 12px 8px 16px;
    text-align: start;
    border: 0;
    border-radius: 28px;
    background: transparent;
    color: inherit;
    cursor: pointer;
  }
  .type-select:disabled {
    cursor: auto;
  }
  .type-select:focus-visible {
    outline-offset: -2px;
  }
  .type-name {
    display: block;
    overflow-wrap: anywhere;
  }
  .type-select small {
    display: block;
    color: var(--m3c-on-surface-variant);
  }
  .type-entry.current small {
    color: inherit;
  }
  .type-menu {
    position: fixed;
    inset: auto;
    margin: 0;
    border: 0;
    padding: 0;
    background: transparent;
    overflow: visible;
    visibility: hidden;
  }
  .type-menu-item {
    @apply --m3-label-large;
    display: flex;
    align-items: center;
    gap: 12px;
    min-height: 48px;
    padding: 0 12px;
    border: 0;
    background: transparent;
    color: var(--m3c-on-surface);
    cursor: pointer;
    text-align: start;
  }
  .type-menu-item:focus-visible {
    outline-offset: -2px;
  }
  .type-menu-item > :global(svg) {
    flex-shrink: 0;
    color: var(--m3c-on-surface-variant);
  }
  .type-menu-item.destructive,
  .type-menu-item.destructive > :global(svg) {
    color: var(--m3c-error);
  }

  .type-menu-item:disabled {
    color: var(--m3c-on-surface);
    opacity: 0.38;
    cursor: default;
  }
  .type-detail {
    min-width: 0;
    min-height: calc(100dvh - var(--navigation-height) - var(--workspace-top) - 24px);
    display: grid;
    grid-template-rows: auto auto minmax(160px, 1fr);
    gap: 16px;
  }
  .type-detail > :global(section > div.m3-container) {
    --m3v-background: var(--m3c-surface-container-low);
    background-color: var(--m3v-background);
    min-height: 0;
    padding: 0;
  }
  .type-detail > :global(section) {
    display: grid;
    min-height: 0;
  }
  .type-fields-panel .type-heading {
    margin: 0;
  }
  .type-chevron,
  .type-mobile-create {
    display: none;
  }
  .type-detail-header {
    display: flex;
    align-items: center;
    gap: 8px;
    min-height: 56px;
  }
  .type-header-menu {
    flex-shrink: 0;
    margin-inline-start: auto;
  }
  .type-detail-name {
    @apply --m3-title-large;
    min-width: 0;
    overflow-wrap: anywhere;
  }
  .type-heading,
  .type-actions {
    display: flex;
    align-items: center;
    flex-wrap: wrap;
    gap: 8px;
  }
  .type-actions {
    margin-inline-start: auto;
  }
  .type-heading {
    flex: none;
    min-height: 64px;
    margin: -16px -16px 12px;
    border-bottom: 1px solid var(--m3c-outline-variant);
  }
  .type-heading h3 {
    @apply --m3-title-medium;
    margin: 0;
  }
  .type-form {
    container-type: inline-size;
    display: flex;
    flex: 1;
    flex-direction: column;
    min-height: 0;
  }
  .type-form > p {
    padding: 12px 16px;
  }
  .type-fields-split {
    display: grid;
    grid-template-columns: minmax(0, 1fr) minmax(0, 1fr);
    flex: 1;
    min-height: 0;
  }
  .type-field-list,
  .type-field-settings {
    min-height: 0;
    overflow: auto;
  }
  .type-field-list {
    padding: 12px 16px 16px;
  }
  .type-fields {
    list-style: none;
    padding: 0;
    margin: 0;
  }
  .type-field-row {
    display: flex;
    align-items: center;
    height: 56px;
    padding-inline: 8px;
    border-radius: 12px;
    color: var(--m3c-on-surface);
  }
  .type-field-row > :global(button.text:disabled) {
    background-color: transparent;
  }
  .type-field-row + .type-field-row {
    position: relative;
    margin-top: 8px;
  }
  .type-field-row + .type-field-row::before {
    content: '';
    position: absolute;
    inset: -4px 0 auto;
    border-top: 1px solid var(--m3c-outline-variant);
  }
  .type-add-field {
    margin-top: 8px;
  }
  @media (hover: hover) {
    .type-field-row:not(.current):has(.type-field-select:hover) {
      background: color-mix(in srgb, currentColor 8%, transparent);
    }
  }
  .type-field-row.current {
    background: var(--m3c-secondary-container);
    color: var(--m3c-on-secondary-container);
  }
  .type-field-row.drop-before {
    box-shadow: inset 0 2px var(--m3c-primary);
  }
  .type-field-row.drop-after {
    box-shadow: inset 0 -2px var(--m3c-primary);
  }
  .type-field-select {
    flex: 1;
    min-width: 0;
    align-self: stretch;
    padding-inline: 8px;
    text-align: start;
    color: inherit;
    background: transparent;
    border: 0;
    border-radius: 12px;
    cursor: pointer;
  }
  .type-field-select:focus-visible {
    outline-offset: -2px;
  }
  .type-move {
    display: flex;
    align-items: center;
    padding: 8px 4px;
    cursor: grab;
    color: var(--m3c-on-surface-variant);
  }
  .type-field-name {
    display: block;
    overflow: hidden;
    text-overflow: ellipsis;
    white-space: nowrap;
  }
  .type-field-settings {
    @apply --m3-body-medium;
    padding: 20px 12px 16px 16px;
    border-inline-start: 1px solid var(--m3c-outline-variant);
    color: var(--m3c-on-surface-variant);
  }
  .type-field-settings h3 {
    @apply --m3-label-large;
    margin: 0 0 4px;
    padding-inline-start: 12px;
  }
  .type-field-settings label {
    display: flex;
    align-items: center;
    min-height: 44px;
    gap: 12px;
    padding-inline-start: 12px;
  }
  .type-field-settings label:has(input:enabled) {
    cursor: pointer;
  }
  .type-field-hint {
    @apply --m3-body-medium;
  }
  @container (max-width: 532px) {
    .type-fields-split {
      grid-template-columns: minmax(0, 1fr);
    }
    .type-field-list {
      padding-block-end: 12px;
    }
    .type-field-settings {
      padding: 24px 16px 16px;
      border-inline-start: 0;
      border-top: 1px solid var(--m3c-outline-variant);
    }
    .type-field-settings h3,
    .type-field-settings label {
      padding-inline-start: 0;
    }
  }
  @media (min-width: 1001px) and (min-height: 640px) {
    .type-detail {
      height: calc(100dvh - var(--navigation-height) - var(--workspace-top) - 24px);
      grid-template-rows: auto minmax(0, 2fr) minmax(0, 3fr);
    }
  }
  @media (max-width: 1000px) {
    .type-list,
    .type-list-content {
      overflow: visible;
    }
    .type-list {
      padding: 0 0 84px;
      border: 0;
      border-radius: 0;
      background: transparent;
    }
    .type-entry {
      border-radius: 0;
    }
    .type-entry + .type-entry {
      border-top: 1px solid var(--m3c-outline-variant);
    }
    .type-entry.current {
      background: transparent;
      color: var(--m3c-on-surface);
    }
    @media (hover: hover) {
      .type-entry.current:has(.type-select:enabled:hover) {
        background: color-mix(in srgb, currentColor 8%, transparent);
      }
    }
    .type-entry.current small {
      color: var(--m3c-on-surface-variant);
    }
    .type-select {
      border-radius: 0;
      padding-inline: 16px;
    }
    .type-chevron {
      display: flex;
      flex-shrink: 0;
      margin-inline-start: auto;
      color: var(--m3c-on-surface-variant);
    }
    .type-mobile-create,
    .type-edit-fab {
      display: block;
      position: fixed;
      z-index: 20;
      inset-inline-end: calc(16px + env(safe-area-inset-right, 0px));
      bottom: calc(var(--navigation-height) + 16px);
    }
    .type-edit-fab > :global(button.size-normal) {
      padding-inline: 1rem 1.25rem;
    }
    .type-edit-fab > :global(button.size-normal > svg + span) {
      margin-inline-start: 0.75rem;
    }
    .type-edit-fab > :global(button:disabled) {
      background: var(--m3c-surface-container-highest);
      color: var(--m3c-on-surface-variant);
      box-shadow: none;
      cursor: default;
    }
    .type-header-menu {
      display: flex;
      align-items: center;
      gap: 8px;
    }
    .type-header-menu > :global(button),
    .type-back > :global(button) {
      min-inline-size: 48px;
      min-block-size: 48px;
      --m3c-primary: var(--m3c-on-surface-variant);
    }
    .type-create,
    .type-detail,
    .detail-open .type-list {
      display: none;
    }
    .detail-open .type-detail {
      display: grid;
      min-height: calc(100dvh - var(--navigation-height) - env(safe-area-inset-top, 0px));
      gap: 0;
      background: var(--m3c-surface-container-low);
    }
    .type-tabs > :global(.m3-container) {
      background: transparent;
    }
    .type-detail-header {
      min-height: 72px;
      padding: 12px 8px;
    }
    .type-detail-name {
      flex: 1;
    }
    .type-back {
      display: flex;
      flex-shrink: 0;
    }
    .type-detail > :global(section > div.m3-container) {
      border: 0;
      border-radius: 0;
      padding-block-end: 88px;
    }
    .type-fields-split {
      align-content: start;
    }
    /* Keep both tab indicators inside their destination without the Material overshoot. */
    .type-detail :global(.m3-container > .bar) {
      --m3-easing-fast-spatial: 220ms ease-out;
    }
  }
  @media (hover: none) {
    .type-move {
      display: none;
    }
  }
</style>
