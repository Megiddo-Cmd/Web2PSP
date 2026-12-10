import assert from 'node:assert/strict';
import test from 'node:test';
import { getBlobEtag } from '../website/lib/blob-etag.mjs';

test('reads the ETag from the Vercel Blob get result metadata', () => {
  const etag = '"blob-version-123"';
  assert.equal(getBlobEtag({ statusCode: 200, blob: { etag }, stream: {} }), etag);
});

test('returns null when the get result has no usable blob ETag', () => {
  assert.equal(getBlobEtag(null), null);
  assert.equal(getBlobEtag({ statusCode: 200 }), null);
  assert.equal(getBlobEtag({ blob: { etag: '' } }), null);
  assert.equal(getBlobEtag({ blob: { etag: 7 } }), null);
});
