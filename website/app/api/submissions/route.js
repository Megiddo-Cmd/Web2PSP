import { randomUUID } from 'node:crypto';
import { anonymousIpHash, readSession } from '../../../lib/auth.js';
import { json, parseSmallJson, requireSameOrigin } from '../../../lib/http.js';
import { CONSENT_VERSION, listBlobs, queueAtCapacity, queuePath, readJson, releaseAnonymousDailySubmission, releaseDailySubmission, reserveAnonymousDailySubmission, reserveDailySubmission, saveJson, submissionPath } from '../../../lib/storage.js';

export const dynamic = 'force-dynamic';
const USER_PREFIX = /^users\/\d+\/submissions\/[0-9a-f-]+\.json$/i;

function validHttpsUrl(value) {
  if (!value) return '';
  try {
    const url = new URL(value);
    if (url.protocol !== 'https:' || url.username || url.password || value.length > 300) return null;
    return url.toString();
  } catch { return null; }
}

async function publicSubmission(userId, metadata, includeDownload = true) {
  let downloadUrl = null;
  if (includeDownload && metadata.status === 'completed' && metadata.resultPath) {
    const { createDownloadUrl } = await import('../../../lib/storage.js');
    downloadUrl = await createDownloadUrl(metadata.resultPath);
  }
  const queue = metadata.status === 'queued' ? await readJson(queuePath(metadata.id)).catch(() => null) : null;
  return {
    id: metadata.id,
    projectName: metadata.projectName,
    status: metadata.status,
    createdAt: metadata.createdAt,
    expiresAt: metadata.expiresAt,
    failureCode: ['invalid_zip', 'offline_unsupported', 'build_failed', 'worker_unavailable', 'upload_missing'].includes(metadata.failureCode) ? metadata.failureCode : null,
    workerNotice: ['queued', 'building'].includes(metadata.status) && metadata.lastWorkerIssue === 'container_runtime' ? 'retrying' : null,
    downloadUrl,
    needsQueueRepair: metadata.status === 'queued' && (queue?.id !== metadata.id || String(queue.ownerId) !== String(userId)),
  };
}

export async function GET(request) {
  const user = await readSession(request);
  if (!user) return json({ error: '빌드 세션이 만료되었습니다. 페이지를 새로고침해 주세요.' }, 401);
  try {
    const { blobs } = await listBlobs(`users/${user.id}/submissions/`, 50);
    const paths = blobs.map((blob) => blob.pathname).filter((path) => USER_PREFIX.test(path)).slice(0, 50);
    const records = await Promise.all(paths.map((path) => readJson(path).catch(() => null)));
    const submissions = await Promise.all(records.filter(Boolean).sort((a, b) => b.createdAt.localeCompare(a.createdAt)).map((item) => publicSubmission(user.id, item)));
    return json({ submissions });
  } catch {
    return json({ error: '신청 내역을 불러오지 못했습니다.' }, 503);
  }
}

export async function POST(request) {
  if (!requireSameOrigin(request)) return json({ error: '요청 출처가 올바르지 않습니다.' }, 403);
  const user = await readSession(request);
  if (!user) return json({ error: '빌드 세션이 만료되었습니다. 페이지를 새로고침해 주세요.' }, 401);
  let body;
  try { body = await parseSmallJson(request); }
  catch { return json({ error: '신청 정보 형식이 올바르지 않습니다.' }, 400); }
  if (!body || typeof body !== 'object' || Array.isArray(body)) return json({ error: '신청 정보 형식이 올바르지 않습니다.' }, 400);

  const projectName = typeof body.projectName === 'string' ? body.projectName.trim() : '';
  const description = typeof body.description === 'string' ? body.description.trim() : '';
  const projectUrl = validHttpsUrl(typeof body.projectUrl === 'string' ? body.projectUrl.trim() : '');
  const consent = body.consents && typeof body.consents === 'object' ? body.consents : {};
  const allAccepted = consent.nonCommercial === true && consent.nonSensitive === true && consent.providerTerms === true && consent.rights === true;
  if (body.consentVersion !== CONSENT_VERSION || !allAccepted) return json({ error: '접수 조건에 모두 동의해야 합니다.' }, 400);
  if (projectName.length < 2 || projectName.length > 80 || description.length < 10 || description.length > 1200 || projectUrl === null) {
    return json({ error: '프로젝트 이름·설명 또는 공개 링크 형식을 확인해 주세요.' }, 400);
  }

  const id = randomUUID();
  const now = new Date().toISOString();
  try {
    if (await queueAtCapacity()) return json({ error: '현재 대기열이 가득 찼습니다. 나중에 다시 시도해 주세요.' }, 503);
    const reservation = await reserveDailySubmission(user.id, id, now);
    if (!reservation) return json({ error: '계정당 하루 최대 3건까지 신청할 수 있습니다.' }, 429);
    let ipHash = null;
    if (user.type === 'guest') {
      ipHash = anonymousIpHash(request);
      if (!ipHash) {
        await releaseDailySubmission(user.id, id);
        return json({ error: '요청을 확인할 수 없어 신청을 처리하지 못했습니다.' }, 503);
      }
      let ipReservation;
      try { ipReservation = await reserveAnonymousDailySubmission(ipHash, id, now); }
      catch (error) {
        await releaseDailySubmission(user.id, id);
        throw error;
      }
      if (!ipReservation) {
        await releaseDailySubmission(user.id, id);
        return json({ error: '익명 신청은 같은 네트워크에서 하루 최대 3건까지 가능합니다.' }, 429);
      }
    }
    const metadata = {
      id,
      ownerId: user.id,
      projectName,
      description,
      projectUrl,
      status: 'awaiting_upload',
      createdAt: now,
      expiresAt: new Date(Date.now() + 7 * 24 * 60 * 60 * 1000).toISOString(),
      consentVersion: CONSENT_VERSION,
      consents: { nonCommercial: true, nonSensitive: true, providerTerms: true, rights: true },
      consentedAt: now,
      attempt: 0,
      uploadPath: `uploads/${id}.zip`,
      resultPath: null,
      failureCode: null,
    };
    try { await saveJson(submissionPath(user.id, id), metadata, 7); }
    catch (error) {
      await releaseDailySubmission(user.id, id);
      if (ipHash) await releaseAnonymousDailySubmission(ipHash, id);
      throw error;
    }
    return json({ id }, 201);
  } catch {
    return json({ error: '신청 저장 서비스가 일시적으로 사용할 수 없습니다.' }, 503);
  }
}
