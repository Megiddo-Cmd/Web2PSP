import { BlobPreconditionFailedError, del } from '@vercel/blob';
import { verifyWorkerRequest } from '../../../../lib/worker-auth.js';
import { json, parseSmallJson, validSubmissionId } from '../../../../lib/http.js';
import { queuePath, readJson, readJsonWithEtag, releaseQueueSlot, saveJsonIfMatch, submissionPath } from '../../../../lib/storage.js';
import { MAX_WORKER_ATTEMPTS } from '../../../../lib/worker-retry.mjs';

export const dynamic = 'force-dynamic';
const FAILURE_CODES = new Set(['invalid_zip', 'offline_unsupported', 'build_failed', 'worker_unavailable']);

export async function POST(request) {
  if (!await verifyWorkerRequest(request)) return json({ error: 'worker authentication failed' }, 401);
  let body;
  try { body = await parseSmallJson(request, 2048); }
  catch { return json({ error: 'invalid job payload' }, 400); }
  if (!body || !validSubmissionId(body.id) || !Number.isInteger(body.leaseAttempt) || body.leaseAttempt < 1 || body.leaseAttempt > MAX_WORKER_ATTEMPTS || !FAILURE_CODES.has(body.code)) return json({ error: 'invalid failure payload' }, 400);
  try {
    const marker = await readJson(queuePath(body.id));
    if (!marker || marker.id !== body.id || !/^\d+$/.test(String(marker.ownerId))) return json({ error: 'job not found' }, 404);
    const path = submissionPath(marker.ownerId, body.id);
    const submission = await readJsonWithEtag(path);
    const metadata = submission?.value;
    if (metadata?.status === 'failed' && metadata.failureCode === body.code) return json({ ok: true });
    if (!metadata || metadata.status !== 'building' || metadata.ownerId !== String(marker.ownerId) || metadata.attempt !== body.leaseAttempt) return json({ error: 'job state mismatch' }, 409);
    metadata.status = 'failed';
    metadata.failureCode = body.code;
    metadata.completedAt = new Date().toISOString();
    delete metadata.lastWorkerIssue;
    delete metadata.leaseExpiresAt;
    try { await saveJsonIfMatch(path, metadata, submission.etag, 7); }
    catch (error) {
      if (error instanceof BlobPreconditionFailedError) return json({ error: 'job state changed' }, 409);
      throw error;
    }
    await del(queuePath(body.id));
    await releaseQueueSlot(body.id);
    return json({ ok: true });
  } catch {
    return json({ error: 'job failure could not be recorded' }, 503);
  }
}
