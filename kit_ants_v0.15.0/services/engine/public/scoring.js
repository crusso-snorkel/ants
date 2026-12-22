export const MAX_SOURCE_BYTES = 100_000;
export const MEMORY_BYTES = 1024;
export const RULES_VERSION = 43;
const encoder = new TextEncoder();
// The exact UTF-8 size of the source, whitespace and comments included.
export const sourceBytes = source => encoder.encode(source).byteLength;

export function score(solved, bytes) {
  return solved > 0 && bytes <= MAX_SOURCE_BYTES ? (MAX_SOURCE_BYTES + 1) * solved + MAX_SOURCE_BYTES - bytes : 0;
}
