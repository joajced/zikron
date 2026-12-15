<script lang="ts">
  import { onMount } from 'svelte';
  import { Button, Dialog, TextFieldOutlined, snackbar } from 'm3-svelte';
  import { request, readStored, writeStored, type Deck, type Template } from '../lib/api';
  import { sanitize } from '../lib/cardContent';
  import {
    csvSeparators,
    fieldHtml,
    importRequestLimit,
    parseCsv,
    type CsvFile
  } from '../lib/csvImport';

  let { onClose, onImported }: { onClose: () => void; onImported: () => void } = $props();

  type MappedRow = { line: number; fields: Record<string, string>; tags: string[] };
  type PreviewResponse = { token: string; duplicates: number[] };
  type Preview = PreviewResponse & { rows: MappedRow[] };
  const preferenceKey = 'zikron.csvImportTemplates';

  let open = $state(true);
  let loadingOptions = $state(true);
  let busy = $state(false);
  let decks = $state<Deck[]>([]);
  let templates = $state<Template[]>([]);
  let remembered: Record<string, string> = {};
  let deckId = $state('');
  let templateId = $state('');
  const template = $derived(templates.find(item => item.id === templateId));
  let source = $state('');
  let csv = $state<CsvFile | null>(null);
  let separator = $state(',');
  let allowHtml = $state(false);
  let mapping = $state<Record<string, string>>({});
  let tagColumn = $state('');
  let batchTags = $state('');
  let error = $state('');
  let preview = $state<Preview | null>(null);
  let allowed = $state<number[]>([]);
  let invalid = $state<{ line: number; message: string }[]>([]);
  const readyCount = $derived(
    preview ? preview.rows.length - preview.duplicates.length + allowed.length : 0
  );

  onMount(() => {
    remembered = readStored(localStorage, preferenceKey, {});
    void loadOptions();
  });

  async function loadOptions() {
    loadingOptions = true;
    error = '';
    try {
      const [availableDecks, availableTemplates] = await Promise.all([
        request<Deck[]>('/api/decks'),
        request<Template[]>('/api/templates')
      ]);
      decks = [...availableDecks].sort((a, b) => a.name.localeCompare(b.name));
      templates = availableTemplates;
    } catch (failure) {
      showError(failure);
    } finally {
      loadingOptions = false;
    }
  }

  function showError(failure: unknown) {
    error = failure instanceof Error ? failure.message : 'Something went wrong.';
  }

  function resetPreview() {
    preview = null;
    allowed = [];
    invalid = [];
    error = '';
  }

  function setInitialMapping(file: CsvFile | null, type: Template | undefined) {
    mapping = {};
    tagColumn = '';
    if (!file || !type) return;
    const columnNames = file.columns.map(name => name.trim().toLowerCase());
    const suggestions = type.fieldDefinitions.map(field =>
      columnNames.indexOf(field.name.trim().toLowerCase())
    );
    const usePosition = !file.namedColumns || suggestions.every(index => index < 0);
    type.fieldDefinitions.forEach((field, index) => {
      const column = usePosition ? index : suggestions[index];
      if (column >= 0 && column < file.columns.length) mapping[field.id] = String(column);
    });
    const tags = columnNames.indexOf('tags');
    if (tags >= 0 && !Object.values(mapping).includes(String(tags))) tagColumn = String(tags);
  }

  function selectDeck(value: string) {
    resetPreview();
    deckId = value;
    const last = templates.find(item => item.id === remembered[value]);
    selectTemplate(last?.id ?? (templates.length === 1 ? templates[0].id : ''));
  }

  function selectTemplate(value: string) {
    resetPreview();
    templateId = value;
    setInitialMapping(
      csv,
      templates.find(item => item.id === value)
    );
  }

  async function selectFile(event: Event) {
    const file = (event.currentTarget as HTMLInputElement).files?.[0];
    if (!file) return;
    resetPreview();
    busy = true;
    source = '';
    csv = null;
    try {
      if (file.size > importRequestLimit)
        throw new Error('This file is too large. Split it into smaller batches.');
      const bytes = await file.arrayBuffer();
      try {
        source = new TextDecoder('utf-8', { fatal: true }).decode(bytes);
      } catch {
        throw new Error('Save the file as UTF-8 and try again.');
      }
      const parsed = parseCsv(source);
      csv = parsed;
      separator = parsed.separator;
      allowHtml = parsed.allowHtml;
      setInitialMapping(parsed, template);
    } catch (failure) {
      showError(failure);
    } finally {
      busy = false;
    }
  }

  function selectSeparator(value: string) {
    resetPreview();
    separator = value;
    try {
      csv = parseCsv(source, value);
      setInitialMapping(csv, template);
    } catch (failure) {
      csv = null;
      showError(failure);
    }
  }

  function mappedRows(file: CsvFile, type: Template) {
    const allTags = batchTags
      .split(',')
      .map(tag => tag.trim())
      .filter(Boolean);
    const rows: MappedRow[] = [];
    const issues: typeof invalid = [];
    const first = type.fieldDefinitions[0].id;
    const previewNode = document.createElement('template');

    for (const { line, values } of file.rows) {
      if (values.length !== file.columns.length) {
        issues.push({
          line,
          message: 'Expected ' + file.columns.length + ' columns, found ' + values.length + '.'
        });
        continue;
      }

      const fields: Record<string, string> = {};
      for (const field of type.fieldDefinitions) {
        const index = mapping[field.id];
        if (index !== undefined && index !== '')
          fields[field.id] = fieldHtml(values[Number(index)], allowHtml);
      }
      const firstText = values[Number(mapping[first])];
      previewNode.innerHTML = allowHtml ? sanitize(firstText) : '';
      const visibleText = allowHtml ? (previewNode.content.textContent ?? '') : firstText;
      if (!visibleText.trim()) {
        issues.push({ line, message: 'Enter a value for ' + type.fieldDefinitions[0].name + '.' });
        continue;
      }

      const tagsFromRow =
        tagColumn === '' ? [] : values[Number(tagColumn)].trim().split(/\s+/).filter(Boolean);
      rows.push({ line, fields, tags: [...new Set([...allTags, ...tagsFromRow])] });
    }
    invalid = issues;
    return rows;
  }

  async function reviewImport() {
    const file = csv;
    const type = template;
    if (!file || !deckId || !type) return;
    resetPreview();
    busy = true;
    try {
      if (!type.fieldDefinitions.length || !mapping[type.fieldDefinitions[0].id]) {
        throw new Error('Choose a column for the first template field.');
      }
      const rows = mappedRows(file, type);
      if (!rows.length) throw new Error('There are no valid rows to import.');
      const body =
        '{"deckId":' +
        deckId +
        ',"templateId":' +
        type.id +
        ',"templateRevision":' +
        JSON.stringify(type.revision) +
        ',"rows":' +
        JSON.stringify(rows.map(({ fields, tags }) => ({ fields, tags }))) +
        '}';
      if (new TextEncoder().encode(body).length > importRequestLimit) {
        throw new Error(
          'This batch is too large to import at once. Split the CSV into smaller batches.'
        );
      }
      const result = await request<PreviewResponse>(
        '/api/cards/import/preview',
        undefined,
        'POST',
        undefined,
        body
      );
      preview = { ...result, rows };
    } catch (failure) {
      showError(failure);
    } finally {
      busy = false;
    }
  }

  async function confirmImport() {
    if (!preview || !readyCount) return;
    busy = true;
    error = '';
    try {
      const { created, skipped } = await request<{ created: number; skipped: number }>(
        '/api/cards/import',
        {
          token: preview.token,
          allowDuplicates: allowed
        }
      );
      const notImported = skipped + invalid.length;
      remembered = { ...remembered, [deckId]: templateId };
      writeStored(localStorage, preferenceKey, remembered);
      snackbar(
        'Imported ' +
          created +
          (created === 1 ? ' card.' : ' cards.') +
          (notImported ? ' Skipped ' + notImported + '.' : '')
      );
      onImported();
      open = false;
    } catch (failure) {
      showError(failure);
    } finally {
      busy = false;
    }
  }
</script>

<Dialog
  id="csv-import-dialog"
  headline="Import file"
  aria-label="Import file"
  bind:open
  closedby="closerequest"
  onclose={onClose}
  oncancel={event => {
    if (busy) event.preventDefault();
  }}
>
  <form
    id="csv-import-form"
    class="form-stack"
    onsubmit={event => {
      event.preventDefault();
      if (preview) void confirmImport();
      else void reviewImport();
    }}
  >
    <section aria-labelledby="csv-file-heading">
      <h2 id="csv-file-heading">File</h2>
      <label class="import-control">
        <span>Vocabulary file</span>
        <input
          type="file"
          accept=".csv,.txt,.tsv,text/csv,text/plain,text/tab-separated-values"
          onchange={selectFile}
          disabled={busy}
        />
      </label>
      {#if csv || source}
        <label class="import-control">
          <span>Field separator</span>
          <select
            value={separator}
            onchange={event => selectSeparator(event.currentTarget.value)}
            disabled={busy}
          >
            {#each csvSeparators as option (option.value)}<option value={option.value}
                >{option.name}</option
              >{/each}
          </select>
        </label>
      {/if}
      {#if csv}
        <label class="import-checkbox">
          <input type="checkbox" bind:checked={allowHtml} onchange={resetPreview} disabled={busy} />
          Allow HTML in fields
        </label>
        <div class="import-preview-table">
          <table>
            <caption class="sr-only">Source file preview</caption>
            <thead>
              <tr
                >{#each csv.columns as column, index (index)}<th scope="col"
                    >{index + 1}. {column}</th
                  >{/each}</tr
              >
            </thead>
            <tbody>
              {#each csv.rows.slice(0, 5) as row (row.line)}
                <tr>
                  {#each csv.columns as _, index (index)}
                    <td><div dir="auto">{row.values[index] ?? ''}</div></td>
                  {/each}
                </tr>
              {/each}
            </tbody>
          </table>
        </div>
      {/if}
    </section>

    <section aria-labelledby="csv-options-heading">
      <h2 id="csv-options-heading">Import options</h2>
      {#if loadingOptions}
        <p class="muted" role="status">Loading decks and templates…</p>
      {:else if !decks.length || !templates.length}
        <Button type="button" variant="text" onclick={loadOptions}
          >Reload decks and templates</Button
        >
      {:else}
        <label class="import-control">
          <span>Deck</span>
          <select
            value={deckId}
            onchange={event => selectDeck(event.currentTarget.value)}
            disabled={busy}
          >
            <option value="" disabled>Choose a deck</option>
            {#each decks as deck (deck.id)}<option value={deck.id}>{deck.name}</option>{/each}
          </select>
        </label>
        <label class="import-control">
          <span>Template</span>
          <select
            value={templateId}
            onchange={event => selectTemplate(event.currentTarget.value)}
            disabled={busy || !deckId}
          >
            <option value="" disabled>Choose a template</option>
            {#each templates as item (item.id)}<option value={item.id}>{item.name}</option>{/each}
          </select>
        </label>
        <TextFieldOutlined
          label="Tags for all cards (comma-separated)"
          bind:value={batchTags}
          oninput={resetPreview}
          disabled={busy}
          autocomplete="off"
        />
      {/if}
    </section>

    {#if csv && template}
      {@const columns = csv.columns}
      <section aria-labelledby="csv-mapping-heading">
        <h2 id="csv-mapping-heading">Field mapping</h2>
        {#each template.fieldDefinitions as field, index (field.id)}
          <label class="import-control">
            <span dir="auto">{field.name}</span>
            <select
              value={mapping[field.id] ?? ''}
              onchange={event => {
                resetPreview();
                mapping[field.id] = event.currentTarget.value;
              }}
              disabled={busy}
            >
              <option value="" disabled={index === 0}
                >{index === 0 ? 'Choose a column' : 'None'}</option
              >
              {#each columns as column, columnIndex (columnIndex)}
                <option value={String(columnIndex)}>{columnIndex + 1}. {column}</option>
              {/each}
            </select>
          </label>
        {/each}
        <label class="import-control">
          <span>Tags from file</span>
          <select bind:value={tagColumn} onchange={resetPreview} disabled={busy}>
            <option value="">None</option>
            {#each columns as column, index (index)}<option value={String(index)}
                >{index + 1}. {column}</option
              >{/each}
          </select>
        </label>
      </section>
    {/if}

    {#if invalid.length}
      <section aria-labelledby="csv-errors-heading">
        <h2 id="csv-errors-heading">Rows to skip</h2>
        <ul class="import-feedback-list">
          {#each invalid as issue (issue.line)}<li>Line {issue.line}. {issue.message}</li>{/each}
        </ul>
      </section>
    {/if}
    {#if preview && template}
      <section aria-labelledby="csv-preview-heading">
        <h2 id="csv-preview-heading">Import preview</h2>
        <p role="status">
          {readyCount} ready to import · {preview.rows.length - readyCount + invalid.length} to skip
        </p>
        <dl class="import-example">
          {#each template.fieldDefinitions as field (field.id)}
            <dt>{field.name}</dt>
            <dd dir="auto">{@html sanitize(preview.rows[0].fields[field.id] ?? '')}</dd>
          {/each}
          {#if preview.rows[0].tags.length}
            <dt>Tags</dt>
            <dd>{preview.rows[0].tags.join(', ')}</dd>
          {/if}
        </dl>
        {#if preview.duplicates.length}
          {@const firstId = template.fieldDefinitions[0].id}
          <fieldset>
            <legend>Possible duplicates</legend>
            <div class="import-feedback-list">
              {#each preview.duplicates as index (index)}
                {@const row = preview.rows[index]}
                <label class="import-checkbox">
                  <input type="checkbox" value={index} bind:group={allowed} disabled={busy} />
                  <span
                    >Add line {row.line} as a separate card ·
                    <bdi>{@html sanitize(row.fields[firstId])}</bdi></span
                  >
                </label>
              {/each}
            </div>
          </fieldset>
        {/if}
      </section>
    {/if}
    {#if error}<p class="form-error" role="alert">{error}</p>{/if}
  </form>

  {#snippet buttons()}
    <Button
      variant="text"
      type="button"
      onclick={() => {
        open = false;
      }}
      disabled={busy}>Cancel</Button
    >
    {#if preview && error}
      <Button variant="text" type="button" onclick={reviewImport} disabled={busy}
        >Preview again</Button
      >
    {/if}
    <Button
      type="submit"
      form="csv-import-form"
      disabled={busy ||
        loadingOptions ||
        !csv ||
        !deckId ||
        !template ||
        (preview !== null && !readyCount)}
    >
      {preview
        ? busy
          ? 'Importing…'
          : 'Import ' + readyCount + (readyCount === 1 ? ' card' : ' cards')
        : busy
          ? 'Preparing…'
          : 'Preview import'}
    </Button>
  {/snippet}
</Dialog>

<style>
  :global(dialog#csv-import-dialog) {
    width: min(660px, calc(100vw - 32px));
    min-width: 0;
    max-height: calc(100dvh - 36px);
  }
  section {
    display: grid;
    gap: 12px;
    min-width: 0;
  }
  section + section {
    border-top: 1px solid var(--m3c-outline-variant);
    padding-top: 16px;
  }
  h2 {
    font-size: 16px;
    font-weight: 500;
    margin: 0;
  }
  p {
    margin: 0;
  }
  .import-control {
    display: grid;
    grid-template-columns: minmax(0, 1fr) minmax(0, 1.4fr);
    align-items: center;
    gap: 8px 16px;
  }
  .import-control :is(input, select) {
    min-width: 0;
    max-width: 100%;
    font: inherit;
    color: inherit;
  }
  .import-control select {
    min-height: 40px;
    padding-inline: 8px;
    border: 1px solid var(--m3c-outline);
    border-radius: 4px;
    background: var(--m3c-surface-container-high);
  }
  .import-checkbox {
    display: flex;
    align-items: baseline;
    gap: 8px;
    overflow-wrap: anywhere;
  }
  .import-checkbox input {
    accent-color: var(--m3c-primary);
    flex-shrink: 0;
  }
  .import-preview-table {
    max-width: 100%;
    overflow-x: auto;
  }
  table {
    width: 100%;
    border-collapse: collapse;
  }
  th,
  td {
    padding: 8px;
    text-align: start;
    border-bottom: 1px solid var(--m3c-outline-variant);
  }
  th {
    background: var(--m3c-surface-container-highest);
  }
  td div {
    max-width: 30ch;
    overflow: hidden;
    text-overflow: ellipsis;
    white-space: nowrap;
  }
  .import-example {
    display: grid;
    grid-template-columns: minmax(0, 1fr) minmax(0, 1.4fr);
    gap: 8px 16px;
    margin: 0;
  }
  .import-example dt {
    color: var(--m3c-on-surface-variant);
  }
  .import-example dd {
    margin: 0;
    overflow-wrap: anywhere;
  }
  fieldset {
    min-width: 0;
    border: 1px solid var(--m3c-outline-variant);
  }
  .import-feedback-list {
    max-height: 160px;
    overflow-y: auto;
    margin: 0;
  }
  @media (max-width: 480px) {
    .import-control {
      grid-template-columns: minmax(0, 1fr);
    }
  }
</style>
