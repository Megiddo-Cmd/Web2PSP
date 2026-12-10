import { BlobPreconditionFailedError, del } from '@vercel/blob';
import { verifyWorkerRequest } from '../../../../lib/worker-auth.js';
import { json, parseSmallJson, validSubmissionId } from '../../../../lib/http.js';
import { blobHead, MAX_RESULT_BYTES, queuePath, readJson, readJsonWithEtag, releaseQueueSlot, resultPath, saveJsonIfMatch, submissionPath } from '../../../../lib/storage.js';
import { MAX_WORKER_ATTEMPTS } from '../../../../lib/worker-retry.mjs';

export const dynamic = 'force-dynamic';

export async function POST(request) {
  if (!await verifyWorkerRequest(request)) return json({ error: 'worker authentication failed' }, 401);
  let body;
  try { body = await parseSmallJson(request, 2048); }
  catch { return json({ error: 'invalid job payload' }, 400); }
  if (!body || !validSubmissionId(body.id) || !Number.isInteger(body.leaseAttempt) || body.leaseAttempt < 1 || body.leaseAttempt > MAX_WORKER_ATTEMPTS) return json({ error: 'invalid job id' }, 400);
  try {
    const marker = await readJson(queuePath(body.id));
    if (!marker) return json({ error: 'job not found' }, 404);
    if (marker.id !== body.id || !/^\d+$/.test(String(marker.ownerId))) return json({ error: 'job not found' }, 404);
    const path = submissionPath(marker.ownerId, body.id);
    const submission = await readJsonWithEtag(path);
    const metadata = submission?.value;
    if (!metadata || metadata.status !== 'building' || metadata.ownerId !== String(marker.ownerId) || metadata.attempt !== body.leaseAttempt) return json({ error: 'job state mismatch' }, 409);
    const completedResultPath = resultPath(body.id, body.leaseAttempt);
    const result = await blobHead(completedResultPath);
    if (result.size < 4 || result.size > MAX_RESULT_BYTES) return json({ error: 'result size invalid' }, 400);
    metadata.status = 'completed';
    metadata.resultPath = completedResultPath;
    metadata.completedAt = new Date().toISOString();
    metadata.expiresAt = result.expiresAt ? result.expiresAt.toISOString() : new Date(Date.now() + 7 * 24 * 60 * 60 * 1000).toISOString();
    metadata.failureCode = null;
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
    return json({ error: 'job completion could not be recorded' }, 503);
  }
}
