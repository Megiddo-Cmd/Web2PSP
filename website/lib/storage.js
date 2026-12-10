import { BlobPreconditionFailedError, del, get, head, issueSignedToken, list, presignUrl, put } from '@vercel/blob';
import { reserveFixedSlot } from './reservations.js';
import { workerResultPath } from './worker-retry.mjs';
import { getBlobEtag } from './blob-etag.mjs';

export const MAX_UPLOAD_BYTES = 50 * 1024 * 1024;
export const MAX_RESULT_BYTES = 100 * 1024 * 1024;
export const CONSENT_VERSION = '2026-12-05-v1';
export const PRIVATE_ACCESS = 'private';

export function isBlobPreconditionFailed(error) {
  return error instanceof BlobPreconditionFailedError
    || error?.constructor?.name === 'BlobPreconditionFailedError'
    || error?.message === 'Vercel Blob: Precondition failed: ETag mismatch.';
}

export function submissionPath(userId, id) {
  return `users/${userId}/submissions/${id}.json`;
}
export function uploadPath(id) { return `uploads/${id}.zip`; }
export function resultPath(id, attempt) { return workerResultPath(id, attempt); }
export function queuePath(id) { return `queue/${id}.json`; }
const dailySlotPaths = (userId) => Array.from({ length: 3 }, (_, index) => `limits/daily/${userId}/slot-${index}.json`);
const anonymousDailySlotPaths = (ipHash) => Array.from({ length: 3 }, (_, index) => `limits/anonymous-daily/${ipHash}/slot-${index}.json`);
const queueSlotPaths = () => Array.from({ length: 10 }, (_, index) => `limits/queue/slot-${index}.json`);

async function readSlot(pathname) {
  const result = await get(pathname, { access: PRIVATE_ACCESS, useCache: false });
  if (!result || result.statusCode !== 200 || !result.stream) return null;
  return { value: JSON.parse(await new Response(result.stream).text()), etag: getBlobEtag(result) };
}

async function writeSlot(pathname, value, etag, ttlDays) {
  return put(pathname, JSON.stringify(value), {
    access: PRIVATE_ACCESS,
    contentType: 'application/json',
    cacheControlMaxAge: 60,
    addRandomSuffix: false,
    allowOverwrite: Boolean(etag),
    ...(etag ? { ifMatch: etag } : {}),
    ttlDays,
  });
}

export async function reserveDailySubmission(userId, id, createdAt) {
  const now = Date.parse(createdAt);
  return reserveFixedSlot({
    paths: dailySlotPaths(userId),
    id,
    record: { id, ownerId: String(userId), createdAt },
    read: readSlot,
    create: (pathname, record) => writeSlot(pathname, record, null, 1),
    replace: (pathname, record, etag) => writeSlot(pathname, record, etag, 1),
    isReusable: (value) => !Number.isFinite(Date.parse(value?.createdAt)) || Date.parse(value.createdAt) <= now - 24 * 60 * 60 * 1000,
  });
}

export async function releaseDailySubmission(userId, id) {
  for (const pathname of dailySlotPaths(userId)) {
    try {
      const slot = await readSlot(pathname);
      if (slot?.value?.id === id) await del(pathname, { ifMatch: slot.etag });
    } catch { /* expire naturally if a concurrent update prevents release */ }
  }
}

export async function reserveAnonymousDailySubmission(ipHash, id, createdAt) {
  const now = Date.parse(createdAt);
  return reserveFixedSlot({
    paths: anonymousDailySlotPaths(ipHash),
    id,
    record: { id, createdAt },
    read: readSlot,
    create: (pathname, record) => writeSlot(pathname, record, null, 1),
    replace: (pathname, record, etag) => writeSlot(pathname, record, etag, 1),
    isReusable: (value) => !Number.isFinite(Date.parse(value?.createdAt)) || Date.parse(value.createdAt) <= now - 24 * 60 * 60 * 1000,
  });
}

export async function releaseAnonymousDailySubmission(ipHash, id) {
  for (const pathname of anonymousDailySlotPaths(ipHash)) {
    try {
      const slot = await readSlot(pathname);
      if (slot?.value?.id === id) await del(pathname, { ifMatch: slot.etag });
    } catch { /* expire naturally if a concurrent update prevents release */ }
  }
}

export async function reserveQueueSlot(id, ownerId, createdAt) {
  return reserveFixedSlot({
    paths: queueSlotPaths(),
    id,
    record: { id, ownerId: String(ownerId), createdAt },
    read: readSlot,
    create: (pathname, record) => writeSlot(pathname, record, null, 7),
    replace: (pathname, record, etag) => writeSlot(pathname, record, etag, 7),
    isReusable: () => false,
  });
}

export async function queueAtCapacity() {
  const slots = await Promise.all(queueSlotPaths().map(readSlot));
  return slots.every(Boolean);
}

export async function releaseQueueSlot(id) {
  for (const pathname of queueSlotPaths()) {
    try {
      const slot = await readSlot(pathname);
      if (slot?.value?.id === id) await del(pathname, { ifMatch: slot.etag });
    } catch { /* queue slot expires after seven days if release is unavailable */ }
  }
}

export async function saveJson(pathname, value, ttlDays = 7) {
  return put(pathname, JSON.stringify(value), {
    access: PRIVATE_ACCESS,
    contentType: 'application/json',
    cacheControlMaxAge: 60,
    addRandomSuffix: false,
    allowOverwrite: true,
    ttlDays,
  });
}

export async function readJsonWithEtag(pathname) {
  const result = await get(pathname, { access: PRIVATE_ACCESS, useCache: false });
  if (!result || result.statusCode !== 200 || !result.stream) return null;
  const raw = await new Response(result.stream).text();
  return { value: JSON.parse(raw), etag: getBlobEtag(result) };
}

export async function saveJsonIfMatch(pathname, value, etag, ttlDays = 7) {
  if (typeof etag !== 'string' || !etag) throw new Error('blob ETag is required for conditional update');
  return put(pathname, JSON.stringify(value), {
    access: PRIVATE_ACCESS,
    contentType: 'application/json',
    cacheControlMaxAge: 60,
    addRandomSuffix: false,
    allowOverwrite: true,
    ifMatch: etag,
    ttlDays,
  });
}

export async function readJson(pathname) {
  const result = await get(pathname, { access: PRIVATE_ACCESS, useCache: false });
  if (!result || result.statusCode !== 200 || !result.stream) return null;
  const raw = await new Response(result.stream).text();
  return JSON.parse(raw);
}

export async function listBlobs(prefix, limit = 100) {
  return list({ prefix, limit });
}

export async function createUploadUrl(id) {
  const pathname = uploadPath(id);
  const validUntil = Date.now() + 10 * 60 * 1000;
  const token = await issueSignedToken({
    pathname,
    operations: ['put'],
    allowedContentTypes: ['application/zip'],
    maximumSizeInBytes: MAX_UPLOAD_BYTES,
    validUntil,
  });
  const { presignedUrl } = await presignUrl(token, {
    operation: 'put',
    pathname,
    access: PRIVATE_ACCESS,
    allowedContentTypes: ['application/zip'],
    maximumSizeInBytes: MAX_UPLOAD_BYTES,
    addRandomSuffix: false,
    allowOverwrite: true,
    contentType: 'application/zip',
    cacheControlMaxAge: 60,
    ttlDays: 7,
    validUntil,
  });
  return presignedUrl;
}

export async function createDownloadUrl(pathname, lifetimeMs = 5 * 60 * 1000) {
  const validUntil = Date.now() + lifetimeMs;
  const token = await issueSignedToken({ pathname, operations: ['get'], validUntil });
  const { presignedUrl } = await presignUrl(token, {
    operation: 'get', pathname, access: PRIVATE_ACCESS, validUntil,
  });
  return presignedUrl;
}

export async function createWorkerUrls(id, attempt) {
  const inputPath = uploadPath(id);
  const outputPath = resultPath(id, attempt);
  const validUntil = Date.now() + 55 * 60 * 1000;
  const getToken = await issueSignedToken({ pathname: inputPath, operations: ['get'], validUntil });
  const putToken = await issueSignedToken({
    pathname: outputPath,
    operations: ['put'],
    allowedContentTypes: ['application/octet-stream'],
    maximumSizeInBytes: MAX_RESULT_BYTES,
    validUntil,
  });
  const input = await presignUrl(getToken, {
    operation: 'get', pathname: inputPath, access: PRIVATE_ACCESS, validUntil, useCache: false,
  });
  const output = await presignUrl(putToken, {
    operation: 'put',
    pathname: outputPath,
    access: PRIVATE_ACCESS,
    allowedContentTypes: ['application/octet-stream'],
    maximumSizeInBytes: MAX_RESULT_BYTES,
    addRandomSuffix: false,
    allowOverwrite: true,
    contentType: 'application/octet-stream',
    cacheControlMaxAge: 60,
    ttlDays: 7,
    validUntil,
  });
  return { inputUrl: input.presignedUrl, outputUrl: output.presignedUrl };
}

export async function blobHead(pathname) {
  return head(pathname, { access: PRIVATE_ACCESS });
}
