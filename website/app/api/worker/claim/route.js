import { del } from '@vercel/blob';
import { verifyWorkerRequest } from '../../../../lib/worker-auth.js';
import { json, parseSmallJson } from '../../../../lib/http.js';
import { blobHead, createWorkerUrls, listBlobs, MAX_UPLOAD_BYTES, queuePath, readJson, releaseQueueSlot, saveJson, submissionPath, uploadPath } from '../../../../lib/storage.js';

export const dynamic = 'force-dynamic';

async function failJob(marker, metadata, code) {
  metadata.status = 'failed';
  metadata.failureCode = code;
  metadata.completedAt = new Date().toISOString();
  await saveJson(submissionPath(marker.ownerId, marker.id), metadata, 7);
  await del(queuePath(marker.id));
  await releaseQueueSlot(marker.id);
}

export async function POST(request) {
  if (!await verifyWorkerRequest(request)) return json({ error: 'worker authentication failed' }, 401);
  let stage = 'list_queue';
  try {
    const result = await listBlobs('queue/', 50);
    const candidates = result.blobs.slice().sort((a, b) => a.uploadedAt.getTime() - b.uploadedAt.getTime());
    for (const candidate of candidates) {
      const id = candidate.pathname.slice('queue/'.length).replace(/\.json$/, '');
      if (!/^[0-9a-f-]{36}$/i.test(id)) continue;
      stage = 'read_queue_marker';
      const marker = await readJson(queuePath(id)).catch(() => null);
      if (!marker || marker.id !== id || !/^\d+$/.test(String(marker.ownerId))) continue;
      const path = submissionPath(marker.ownerId, id);
      stage = 'read_submission';
      const metadata = await readJson(path).catch(() => null);
      if (!metadata || metadata.id !== id || metadata.ownerId !== String(marker.ownerId)) continue;
      if (['completed', 'failed'].includes(metadata.status)) {
        stage = 'cleanup_terminal_job';
        await del(queuePath(id));
        await releaseQueueSlot(id);
        continue;
      }
      if (metadata.status === 'building' && Date.parse(metadata.leaseExpiresAt || '') > Date.now()) continue;
      if (!['queued', 'building'].includes(metadata.status)) continue;
      if ((metadata.attempt || 0) >= 3) {
        stage = 'mark_retry_exhaustion';
        await failJob(marker, metadata, 'worker_unavailable');
        continue;
      }
      let uploaded;
      stage = 'head_upload';
      try { uploaded = await blobHead(uploadPath(id)); }
      catch {
        stage = 'mark_missing_upload';
        await failJob(marker, metadata, 'upload_missing');
        continue;
      }
      if (uploaded.size < 22 || uploaded.size > MAX_UPLOAD_BYTES) {
        stage = 'mark_invalid_upload';
        await failJob(marker, metadata, 'invalid_zip');
        continue;
      }

      stage = 'create_worker_urls';
      const urls = await createWorkerUrls(id);
      metadata.status = 'building';
      metadata.attempt = (metadata.attempt || 0) + 1;
      metadata.leaseExpiresAt = new Date(Date.now() + 50 * 60 * 1000).toISOString();
      metadata.buildStartedAt = new Date().toISOString();
      stage = 'save_build_lease';
      await saveJson(path, metadata, 7);
      return json({ id, inputUrl: urls.inputUrl, outputUrl: urls.outputUrl, leaseAttempt: metadata.attempt });
    }
    return json({ job: null });
  } catch (error) {
    const errorName = error instanceof Error ? error.name : typeof error;
    const statusCode = Number.isInteger(error?.statusCode) ? error.statusCode : undefined;
    console.error('[worker-claim] internal failure', { stage, errorName, statusCode });
    return json({ error: 'worker queue unavailable', stage }, 503);
  }
}
