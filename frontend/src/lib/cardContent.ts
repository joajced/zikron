import DOMPurify from 'dompurify';
import { request, type Card } from './api';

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
