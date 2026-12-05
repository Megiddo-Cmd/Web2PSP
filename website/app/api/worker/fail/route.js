import { del } from '@vercel/blob';
import { verifyWorkerRequest } from '../../../../lib/worker-auth.js';
import { json, parseSmallJson, validSubmissionId } from '../../../../lib/http.js';
import { queuePath, readJson, releaseQueueSlot, saveJson, submissionPath } from '../../../../lib/storage.js';

export const dynamic = 'force-dynamic';
const FAILURE_CODES = new Set(['invalid_zip', 'offline_unsupported', 'build_failed', 'worker_unavailable']);

export async function POST(request) {
  if (!await verifyWorkerRequest(request)) return json({ error: 'worker authentication failed' }, 401);
  let body;
  try { body = await parseSmallJson(request, 2048); }
  catch { return json({ error: 'invalid job payload' }, 400); }
  if (!body || !validSubmissionId(body.id) || !FAILURE_CODES.has(body.code)) return json({ error: 'invalid failure payload' }, 400);
  try {
    const marker = await readJson(queuePath(body.id));
    if (!marker || marker.id !== body.id || !/^\d+$/.test(String(marker.ownerId))) return json({ error: 'job not found' }, 404);
    const path = submissionPath(marker.ownerId, body.id);
    const metadata = await readJson(path);
    if (metadata?.status === 'failed' && metadata.failureCode === body.code) return json({ ok: true });
    if (!metadata || metadata.status !== 'building' || metadata.ownerId !== String(marker.ownerId)) return json({ error: 'job state mismatch' }, 409);
    metadata.status = 'failed';
    metadata.failureCode = body.code;
    metadata.completedAt = new Date().toISOString();
    delete metadata.leaseExpiresAt;
    await saveJson(path, metadata, 7);
    await del(queuePath(body.id));
    await releaseQueueSlot(body.id);
    return json({ ok: true });
  } catch {
    return json({ error: 'job failure could not be recorded' }, 503);
  }
}
