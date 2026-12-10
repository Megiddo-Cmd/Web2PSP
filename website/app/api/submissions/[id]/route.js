import { readSession } from '../../../../lib/auth.js';
import { json, validSubmissionId } from '../../../../lib/http.js';
import { createDownloadUrl, queuePath, readJson, submissionPath } from '../../../../lib/storage.js';

export const dynamic = 'force-dynamic';

export async function GET(request, context) {
  const user = await readSession(request);
  if (!user) return json({ error: '빌드 세션이 만료되었습니다. 페이지를 새로고침해 주세요.' }, 401);
  const { id } = await context.params;
  if (!validSubmissionId(id)) return json({ error: '신청 ID가 올바르지 않습니다.' }, 400);
  try {
    const metadata = await readJson(submissionPath(user.id, id));
    if (!metadata || metadata.ownerId !== user.id) return json({ error: '신청을 찾을 수 없습니다.' }, 404);
    const downloadUrl = metadata.status === 'completed' && metadata.resultPath ? await createDownloadUrl(metadata.resultPath) : null;
    const queue = metadata.status === 'queued' ? await readJson(queuePath(id)).catch(() => null) : null;
    return json({ submission: {
      id: metadata.id,
      projectName: metadata.projectName,
      status: metadata.status,
      createdAt: metadata.createdAt,
      expiresAt: metadata.expiresAt,
      failureCode: ['invalid_zip', 'offline_unsupported', 'build_failed', 'worker_unavailable', 'upload_missing'].includes(metadata.failureCode) ? metadata.failureCode : null,
      workerNotice: ['queued', 'building'].includes(metadata.status) && metadata.lastWorkerIssue === 'container_runtime' ? 'retrying' : null,
      downloadUrl,
      needsQueueRepair: metadata.status === 'queued' && (queue?.id !== id || String(queue.ownerId) !== user.id),
    } });
  } catch {
    return json({ error: '신청 상태를 불러오지 못했습니다.' }, 503);
  }
}
