import { get, head, issueSignedToken, list, presignUrl, put } from '@vercel/blob';

export const MAX_UPLOAD_BYTES = 50 * 1024 * 1024;
export const MAX_RESULT_BYTES = 100 * 1024 * 1024;
export const CONSENT_VERSION = '2026-12-05-v1';
export const PRIVATE_ACCESS = 'private';

export function submissionPath(userId, id) {
  return `users/${userId}/submissions/${id}.json`;
}
export function uploadPath(id) { return `uploads/${id}.zip`; }
export function resultPath(id) { return `results/${id}/EBOOT.PBP`; }
export function queuePath(id) { return `queue/${id}.json`; }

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

export async function createWorkerUrls(id) {
  const inputPath = uploadPath(id);
  const outputPath = resultPath(id);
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
