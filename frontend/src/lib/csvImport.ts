export type CsvRow = { line: number; values: string[] };
export type CsvFile = {
  columns: string[];
  namedColumns: boolean;
  rows: CsvRow[];
  separator: string;
  allowHtml: boolean;
};

export const importRequestLimit = 64 * 1024;
export const csvSeparators = [
  { value: ',', name: 'Comma' },
  { value: ';', name: 'Semicolon' },
  { value: '\t', name: 'Tab' }
];

function records(text: string, separator: string, startLine: number): CsvRow[] {
  const rows: CsvRow[] = [];
  let values: string[] = [];
  let cell = '';
  let line = startLine;
  let rowLine = line;
  let quoted = false;
  let closedQuote = false;

  function finishCell() {
    values.push(cell);
    cell = '';
    closedQuote = false;
  }

  function finishRow() {
    finishCell();
    if (values.length > 1 || values[0].trim()) rows.push({ line: rowLine, values });
    values = [];
  }

  for (let i = 0; i < text.length; i++) {
    const character = text[i];
    if (quoted) {
      if (character === '"') {
        if (text[i + 1] === '"') {
          cell += '"';
          i++;
        } else {
          quoted = false;
          closedQuote = true;
        }
      } else {
        cell += character;
        if (character === '\n') line++;
      }
    } else if (character === separator) {
      finishCell();
    } else if (character === '\n') {
      finishRow();
      rowLine = ++line;
    } else if (closedQuote || (character === '"' && cell.length)) {
      throw new Error('Unexpected quote or character on line ' + line + '.');
    } else if (character === '"') {
      quoted = true;
    } else {
      cell += character;
    }
  }

  if (quoted)
    throw new Error('An opening quote on or after line ' + rowLine + ' has no closing quote.');
  finishRow();
  return rows;
}

export function parseCsv(source: string, separatorOverride?: string): CsvFile {
  if (source.includes('\0')) throw new Error('Choose a UTF-8 text file without null characters.');
  const text = source.replace(/^\uFEFF/, '').replace(/\r\n?/g, '\n');
  let offset = 0;
  let line = 1;
  let declaredSeparator: string | undefined;
  let header: { text: string; line: number } | undefined;
  let allowHtml = false;

  while (text[offset] === '#') {
    const end = text.indexOf('\n', offset);
    const directive = text.slice(offset, end < 0 ? text.length : end);
    const match = /^#(separator|html|columns):(.*)$/i.exec(directive);
    if (match) {
      const key = match[1].toLowerCase();
      const value = match[2].trim();
      if (key === 'separator') {
        declaredSeparator = csvSeparators.find(
          item => item.name.toLowerCase() === value.toLowerCase()
        )?.value;
        if (!declaredSeparator && !separatorOverride)
          throw new Error('This file declares an unsupported separator.');
      } else if (key === 'html') {
        allowHtml = value.toLowerCase() === 'true';
      } else {
        header = { text: match[2], line };
      }
    } else if (/^#[\w-]+(?: [\w-]+)*:/.test(directive)) {
      throw new Error('Unsupported Anki import directive on line ' + line + '.');
    }
    offset = end < 0 ? text.length : end + 1;
    line++;
  }

  const separator = separatorOverride ?? declaredSeparator ?? ',';
  const rows = records(text.slice(offset), separator, line);
  if (!rows.length) throw new Error('The file has no card rows.');
  const names = header ? (records(header.text, separator, header.line)[0]?.values ?? []) : [];
  const count = names.length || rows[0].values.length;
  const columns = Array.from({ length: count }, (_, i) => names[i]?.trim() || 'Column ' + (i + 1));
  return { columns, namedColumns: names.length > 0, rows, separator, allowHtml };
}

export function fieldHtml(text: string, allowHtml: boolean): string {
  if (allowHtml) return text;
  return text
    .replace(/&/g, '&amp;')
    .replace(/</g, '&lt;')
    .replace(/>/g, '&gt;')
    .replace(/\n/g, '<br>');
}
