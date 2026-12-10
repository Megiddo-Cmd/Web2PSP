import { BlobPreconditionFailedError, del } from '@vercel/blob';
import { verifyWorkerRequest } from '../../../../lib/worker-auth.js';
import { json, parseSmallJson, validSubmissionId } from '../../../../lib/http.js';
import { MAX_WORKER_ATTEMPTS, shouldRetryWorkerFailure } from '../../../../lib/worker-retry.mjs';
import { queuePath, readJson, readJsonWithEtag, releaseQueueSlot, saveJsonIfMatch, submissionPath } from '../../../../lib/storage.js';

export const dynamic = 'force-dynamic';

export async function POST(request) {
  if (!await verifyWorkerRequest(request)) return json({ error: 'worker authentication failed' }, 401);
  let body;
  try { body = await parseSmallJson(request, 2048); }
  catch { return json({ error: 'invalid retry payload' }, 400); }
  if (!body || !validSubmissionId(body.id) || !Number.isInteger(body.leaseAttempt) || body.leaseAttempt < 1 || body.leaseAttempt > MAX_WORKER_ATTEMPTS) {
    return json({ error: 'invalid retry payload' }, 400);
  }

  try {
    const marker = await readJson(queuePath(body.id));
    if (!marker || marker.id !== body.id || !/^\d+$/.test(String(marker.ownerId))) return json({ error: 'job not found' }, 404);
    const path = submissionPath(marker.ownerId, body.id);
    const submission = await readJsonWithEtag(path);
    const metadata = submission?.value;
    if (!metadata || metadata.ownerId !== String(marker.ownerId) || metadata.status !== 'building' || metadata.attempt !== body.leaseAttempt) {
      return json({ error: 'job state mismatch' }, 409);
    }

    metadata.lastWorkerIssue = 'container_runtime';
    delete metadata.leaseExpiresAt;
    if (shouldRetryWorkerFailure(metadata.attempt)) {
      metadata.status = 'queued';
      metadata.failureCode = null;
      try { await saveJsonIfMatch(path, metadata, submission.etag, 7); }
      catch (error) {
        if (error instanceof BlobPreconditionFailedError) return json({ error: 'job state changed' }, 409);
        throw error;
      }
      return json({ status: 'queued', attempt: metadata.attempt });
    }

    metadata.status = 'failed';
    metadata.failureCode = 'worker_unavailable';
    metadata.completedAt = new Date().toISOString();
    try { await saveJsonIfMatch(path, metadata, submission.etag, 7); }
    catch (error) {
      if (error instanceof BlobPreconditionFailedError) return json({ error: 'job state changed' }, 409);
      throw error;
    }
    await del(queuePath(body.id));
    await releaseQueueSlot(body.id);
    return json({ status: 'failed', attempt: metadata.attempt });
  } catch {
    return json({ error: 'worker retry state could not be recorded' }, 503);
  }
}
