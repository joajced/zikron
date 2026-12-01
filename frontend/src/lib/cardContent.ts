import DOMPurify from 'dompurify';
import { request, type Card, type CardType } from './api';

export function sanitize(html: string) {
  return DOMPurify.sanitize(html, {
    USE_PROFILES: { html: true },
    FORBID_TAGS: ['style', 'form', 'input', 'button', 'textarea', 'select'],
    FORBID_ATTR: ['style', 'id']
  });
}
export async function createCard(deckId: string, cardTypeId: string, fields: Record<string, string>, tags: string[]) {
  if (!/^[1-9]\d*$/.test(deckId) || !/^[1-9]\d*$/.test(cardTypeId)) throw new Error('Choose a deck and card type.');
  const body = '{"deckId":' + deckId + ',"cardTypeId":' + cardTypeId
    + ',"fields":' + JSON.stringify(fields) + ',"tags":' + JSON.stringify(tags) + '}';
  return request<Card>('/api/cards', undefined, 'POST', undefined, body);
}

/** Keep presentation separate from Browse's sorting and answer summary. */
export function cardPresentation(type: CardType | undefined) {
  const definitions = type?.fieldDefinitions ?? [];
  const frontIds = type?.frontFieldIds?.length ? type.frontFieldIds : definitions.slice(0, 1).map(field => field.id);
  const front = definitions.filter(field => frontIds.includes(field.id));
  const back = definitions.filter(field => !frontIds.includes(field.id));
  return [
    ...front.map(field => ({ ...field, answer: false, separator: false })),
    ...back.map((field, index) => ({ ...field, answer: true, separator: index === 0 }))
  ];
}
