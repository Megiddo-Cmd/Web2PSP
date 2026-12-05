import { createRemoteJWKSet, jwtVerify } from 'jose';

const JWKS = createRemoteJWKSet(new URL('https://token.actions.githubusercontent.com/.well-known/jwks'));
const REPOSITORY = 'Megiddo-Cmd/Web2PSP';
const REPOSITORY_ID = '1484241071';
const WORKFLOW_REF = 'Megiddo-Cmd/Web2PSP/.github/workflows/offline-psp-worker.yml@refs/heads/main';

export async function verifyWorkerRequest(request) {
  const authorization = request.headers.get('authorization') || '';
  const match = authorization.match(/^Bearer ([A-Za-z0-9._-]+)$/);
  if (!match) return null;
  try {
    const { payload } = await jwtVerify(match[1], JWKS, {
      issuer: 'https://token.actions.githubusercontent.com',
      audience: 'web2psp-porting-portal',
      algorithms: ['RS256'],
      clockTolerance: 30,
      maxTokenAge: '10m',
    });
    if (
      payload.repository !== REPOSITORY ||
      String(payload.repository_id) !== REPOSITORY_ID ||
      payload.repository_visibility !== 'public' ||
      payload.ref !== 'refs/heads/main' ||
      payload.workflow_ref !== WORKFLOW_REF ||
      !['schedule', 'workflow_dispatch'].includes(String(payload.event_name))
    ) return null;
    return { runId: String(payload.run_id || ''), attempt: String(payload.run_attempt || '') };
  } catch {
    return null;
  }
}
