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
  try {
    const result = await listBlobs('queue/', 50);
    const candidates = result.blobs.slice().sort((a, b) => a.uploadedAt.getTime() - b.uploadedAt.getTime());
    for (const candidate of candidates) {
      const id = candidate.pathname.slice('queue/'.length).replace(/\.json$/, '');
      if (!/^[0-9a-f-]{36}$/i.test(id)) continue;
      const marker = await readJson(queuePath(id)).catch(() => null);
      if (!marker || marker.id !== id || !/^\d+$/.test(String(marker.ownerId))) continue;
      const path = submissionPath(marker.ownerId, id);
      const metadata = await readJson(path).catch(() => null);
      if (!metadata || metadata.id !== id || metadata.ownerId !== String(marker.ownerId)) continue;
      if (['completed', 'failed'].includes(metadata.status)) {
        await del(queuePath(id));
        await releaseQueueSlot(id);
        continue;
      }
      if (metadata.status === 'building' && Date.parse(metadata.leaseExpiresAt || '') > Date.now()) continue;
      if (!['queued', 'building'].includes(metadata.status)) continue;
      if ((metadata.attempt || 0) >= 3) {
        await failJob(marker, metadata, 'worker_unavailable');
        continue;
      }
      let uploaded;
      try { uploaded = await blobHead(uploadPath(id)); }
      catch {
        await failJob(marker, metadata, 'upload_missing');
        continue;
      }
      if (uploaded.size < 22 || uploaded.size > MAX_UPLOAD_BYTES) {
        await failJob(marker, metadata, 'invalid_zip');
        continue;
      }

      const urls = await createWorkerUrls(id);
      metadata.status = 'building';
      metadata.attempt = (metadata.attempt || 0) + 1;
      metadata.leaseExpiresAt = new Date(Date.now() + 50 * 60 * 1000).toISOString();
      metadata.buildStartedAt = new Date().toISOString();
      await saveJson(path, metadata, 7);
      return json({ id, inputUrl: urls.inputUrl, outputUrl: urls.outputUrl, leaseAttempt: metadata.attempt });
    }
    return json({ job: null });
  } catch {
    return json({ error: 'worker queue unavailable' }, 503);
  }
}
