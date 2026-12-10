import { readSession } from '../../../../../lib/auth.js';
import { json, requireSameOrigin, validSubmissionId } from '../../../../../lib/http.js';
import { createUploadUrl, readJson, submissionPath } from '../../../../../lib/storage.js';

export const dynamic = 'force-dynamic';

export async function POST(request, context) {
  if (!requireSameOrigin(request)) return json({ error: '요청 출처가 올바르지 않습니다.' }, 403);
  const user = await readSession(request);
  if (!user) return json({ error: '빌드 세션이 만료되었습니다. 페이지를 새로고침해 주세요.' }, 401);
  const { id } = await context.params;
  if (!validSubmissionId(id)) return json({ error: '신청 ID가 올바르지 않습니다.' }, 400);
  try {
    const metadata = await readJson(submissionPath(user.id, id));
    if (!metadata || metadata.ownerId !== user.id || metadata.status !== 'awaiting_upload') return json({ error: '업로드 가능한 신청을 찾을 수 없습니다.' }, 404);
    const uploadUrl = await createUploadUrl(id);
    return json({ uploadUrl });
  } catch {
    return json({ error: '안전한 업로드 권한을 발급하지 못했습니다.' }, 503);
  }
}
