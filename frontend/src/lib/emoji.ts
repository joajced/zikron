import manifest from '../assets/noto-emoji/manifest.json';

const emojiAssets: Record<string, string> = manifest;

export function isValidDeckIcon(value: string): boolean {
  return value === '' || Object.hasOwn(emojiAssets, value);
}

export function emojiAsset(value: string): string | undefined {
  return Object.hasOwn(emojiAssets, value) ? '/emoji/' + emojiAssets[value] : undefined;
}
