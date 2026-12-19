export type Deck = {
  id: string;
  name: string;
  icon: string;
  deckOptionsGroupId: string
};

export type DeckOptionsGroup = {
  id: string;
  name: string;
  config: { newCardsPerDay: number; maximumReviewsPerDay: number };
  scheduling: {
    learningSteps: number[];
    learnAheadLimit: number;
    desiredRetention: number;
    fsrsParameters: number[];
  };
};

export type ReviewCounts = {
  newCards: number;
  learning: number;
  due: number;
  newCompleted: number;
  newTotal: number;
  dueCompleted: number;
  dueTotal: number;
};

export type Card = {
  id: string;
  deckId: string;
  templateId: string;
  fields: Record<string, string>;
  tags: string[];
  dateCreated: number;
  dateModified: number;
  sortField: string;
  reviewPhase: 0 | 1 | 2;
  learningStep: number | null;
  dueDate: number | null;
  lastReviewDate: number | null;
  memoryState: { s_long: number; s_short: number; d: number } | null;
};

export type ScheduledReview = {
  grade: number;
  reviewDate: number;
  interval: number;
  dueDate: number;
  memoryState: NonNullable<Card['memoryState']>;
  completedPhase?: 0 | 2 | null;
};

export type ReviewBatch = {
  currentId: string | null;
  nextId: string | null;
  cards: { id: string; version: string; card?: Card }[];
  templates: Template[];
  intervals: Record<string, ScheduledReview[]>;
  progress: ReviewCounts;
};

export type ReviewReceipt = {
  completedPhase: 0 | 2 | null;
  batch: ReviewBatch
};

export class HttpError extends Error {
  constructor(
    public readonly status: number,
    message: string
  ) {
    super(message);
  }
}

export type FieldDefinition = {
  id: string;
  name: string
};

export type Template = {
  id: string;
  name: string;
  fieldDefinitions: FieldDefinition[];
  sortFieldId: string | null;
  frontFieldIds: string[];
  builtIn: boolean;
  revision: string;
};

export function encodeIntegerId(id: string): string {
  if (!/^[1-9]\d*$/.test(id)) throw new Error('Expected a positive integer ID.');
  return id;
}

export async function request<T>(
  path: string,
  body?: unknown,
  method: 'GET' | 'POST' | 'PATCH' | 'PUT' | 'DELETE' = 'POST',
  signal?: AbortSignal,
  rawBody?: string
): Promise<T> {
  const options: RequestInit = {
    method: body === undefined && rawBody === undefined && method === 'POST' ? 'GET' : method,
    signal,
    headers: { 'Content-Type': 'application/json' },
    body: rawBody ?? (body === undefined ? undefined : JSON.stringify(body))
  };

  let response: Response;
  let responseText: string;

  try {
    response = await fetch(path, options);
    responseText = await response.text();
  } catch (error) {
    if (signal?.aborted) throw error;
    throw new Error('Could not connect to Zikron. Check your connection.', { cause: error });
  }

  if (!response.ok) {
    let message = [502, 503, 504].includes(response.status)
      ? 'Zikron is temporarily unavailable. Try again.'
      : 'Request failed (' + response.status + ').';
    try {
      message = JSON.parse(responseText).error ?? message;
    } catch {
      /* Keep the status message. */
    }
    throw new HttpError(response.status, message);
  }

  if (response.status === 204) return undefined as T;
  // Preserve SQLite's 64-bit identifiers without rounding in JavaScript.
  return JSON.parse(responseText, (key: string, value: unknown, context?: { source?: string }) => {
    if (
      ['id', 'deckId', 'templateId', 'deckOptionsGroupId'].includes(key) &&
      typeof value === 'number'
    ) {
      if (!context?.source && !Number.isSafeInteger(value))
        throw new Error('Unsupported numeric identifier.');
      return context?.source ?? String(value);
    }
    return value;
  }) as T;
}

export function readStored<T>(storage: Storage, key: string, fallback: T): T {
  try {
    return JSON.parse(storage.getItem(key) ?? 'null') ?? fallback;
  } catch {
    return fallback;
  }
}

export function writeStored(storage: Storage, key: string, value: unknown) {
  try {
    if (value === null) storage.removeItem(key);
    else storage.setItem(key, JSON.stringify(value));
  } catch {
    /* The app remains usable when browser storage is disabled. */
  }
}
