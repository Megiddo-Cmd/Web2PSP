import { readSession } from '../../../../../lib/auth.js';
import { json, validSubmissionId } from '../../../../../lib/http.js';
import { createDownloadUrl, readJson, submissionPath } from '../../../../../lib/storage.js';

export const dynamic = 'force-dynamic';

export async function GET(request, context) {
  const user = await readSession(request);
  if (!user) return json({ error: '빌드 세션을 확인해 주세요.' }, 401);
  const { id } = await context.params;
  if (!validSubmissionId(id)) return json({ error: '빌드 ID가 올바르지 않습니다.' }, 400);

  try {
    const metadata = await readJson(submissionPath(user.id, id));
    if (!metadata || metadata.ownerId !== user.id || metadata.status !== 'completed' || !metadata.resultPath) {
      return json({ error: '완료된 EBOOT.PBP를 찾을 수 없습니다.' }, 404);
    }
    const downloadUrl = await createDownloadUrl(metadata.resultPath);
    const response = Response.redirect(downloadUrl, 302);
    response.headers.set('Cache-Control', 'no-store, max-age=0');
    return response;
  } catch {
    return json({ error: '다운로드 링크를 만들지 못했습니다.' }, 503);
  }
}
