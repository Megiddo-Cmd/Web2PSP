import { readSession } from '../../../../../lib/auth.js';
import { json, requireSameOrigin, validSubmissionId } from '../../../../../lib/http.js';
import { blobHead, MAX_UPLOAD_BYTES, queuePath, readJson, reserveQueueSlot, saveJson, submissionPath, uploadPath } from '../../../../../lib/storage.js';

export const dynamic = 'force-dynamic';

export async function POST(request, context) {
  if (!requireSameOrigin(request)) return json({ error: '요청 출처가 올바르지 않습니다.' }, 403);
  const user = await readSession(request);
  if (!user) return json({ error: '로그인이 필요합니다.' }, 401);
  const { id } = await context.params;
  if (!validSubmissionId(id)) return json({ error: '신청 ID가 올바르지 않습니다.' }, 400);
  try {
    const path = submissionPath(user.id, id);
    const metadata = await readJson(path);
    if (!metadata || metadata.ownerId !== user.id) return json({ error: '신청을 찾을 수 없습니다.' }, 404);
    if (metadata.status === 'building' || metadata.status === 'completed') return json({ ok: true });
    if (metadata.status === 'queued') {
      const queue = await readJson(queuePath(id)).catch(() => null);
      if (queue?.id === id && String(queue.ownerId) === user.id) return json({ ok: true, status: 'queued' });
    }
    if (!['awaiting_upload', 'queued'].includes(metadata.status)) return json({ error: '현재 상태에서는 업로드를 완료할 수 없습니다.' }, 409);

    let blob;
    try { blob = await blobHead(uploadPath(id)); }
    catch { return json({ code: 'upload_missing', error: '아직 ZIP 업로드를 확인할 수 없습니다.' }, 409); }
    if (blob.size < 22 || blob.size > MAX_UPLOAD_BYTES) return json({ code: 'invalid_upload', error: 'ZIP 파일 크기가 허용 범위를 벗어났습니다.' }, 400);
    const now = new Date().toISOString();
    const reservation = await reserveQueueSlot(id, user.id, now);
    if (!reservation) return json({ code: 'queue_full', error: '대기열이 가득 찼습니다. ZIP은 저장되어 있으니 나중에 접수 복구를 다시 눌러 주세요.' }, 503);
    metadata.status = 'queued';
    metadata.queueReservationPath = reservation;
    metadata.uploadedAt = now;
    metadata.expiresAt = new Date(Date.now() + 7 * 24 * 60 * 60 * 1000).toISOString();
    await saveJson(path, metadata, 7);
    await saveJson(queuePath(id), { id, ownerId: user.id, createdAt: now }, 7);
    return json({ ok: true, status: 'queued' });
  } catch {
    return json({ error: '업로드를 확인하거나 대기열에 추가하지 못했습니다.' }, 503);
  }
}
