import { del } from '@vercel/blob';
import { verifyWorkerRequest } from '../../../../lib/worker-auth.js';
import { json, parseSmallJson, validSubmissionId } from '../../../../lib/http.js';
import { blobHead, MAX_RESULT_BYTES, queuePath, readJson, releaseQueueSlot, resultPath, saveJson, submissionPath } from '../../../../lib/storage.js';

export const dynamic = 'force-dynamic';

export async function POST(request) {
  if (!await verifyWorkerRequest(request)) return json({ error: 'worker authentication failed' }, 401);
  let body;
  try { body = await parseSmallJson(request, 2048); }
  catch { return json({ error: 'invalid job payload' }, 400); }
  if (!body || !validSubmissionId(body.id)) return json({ error: 'invalid job id' }, 400);
  try {
    const marker = await readJson(queuePath(body.id));
    if (!marker) return json({ error: 'job not found' }, 404);
    if (marker.id !== body.id || !/^\d+$/.test(String(marker.ownerId))) return json({ error: 'job not found' }, 404);
    const path = submissionPath(marker.ownerId, body.id);
    const metadata = await readJson(path);
    if (!metadata || metadata.status !== 'building' || metadata.ownerId !== String(marker.ownerId)) return json({ error: 'job state mismatch' }, 409);
    const result = await blobHead(resultPath(body.id));
    if (result.size < 4 || result.size > MAX_RESULT_BYTES) return json({ error: 'result size invalid' }, 400);
    metadata.status = 'completed';
    metadata.resultPath = resultPath(body.id);
    metadata.completedAt = new Date().toISOString();
    metadata.expiresAt = result.expiresAt ? result.expiresAt.toISOString() : new Date(Date.now() + 7 * 24 * 60 * 60 * 1000).toISOString();
    metadata.failureCode = null;
    delete metadata.leaseExpiresAt;
    await saveJson(path, metadata, 7);
    await del(queuePath(body.id));
    await releaseQueueSlot(body.id);
    return json({ ok: true });
  } catch {
    return json({ error: 'job completion could not be recorded' }, 503);
  }
}
