import { createSessionToken, hasGithubAuth } from '../../../../../lib/auth.js';
import { json, parseSmallJson } from '../../../../../lib/http.js';

export const dynamic = 'force-dynamic';

export async function POST(request) {
  if (!hasGithubAuth()) return json({ error: 'GitHub sign-in is unavailable.', code: 'oauth_unconfigured' }, 503);
  let body;
  try {
    body = await parseSmallJson(request, 4096);
  } catch {
    return json({ error: 'Invalid request.', code: 'invalid_request' }, 400);
  }
  if (!body || typeof body !== 'object' || Array.isArray(body) ||
      Object.keys(body).length !== 1 || typeof body.device_code !== 'string' ||
      body.device_code.length < 1 || body.device_code.length > 5000) {
    return json({ error: 'Invalid request.', code: 'invalid_request' }, 400);
  }

  try {
    const response = await fetch('https://github.com/login/oauth/access_token', {
      method: 'POST',
      headers: { Accept: 'application/json', 'Content-Type': 'application/json' },
      body: JSON.stringify({
        client_id: process.env.GITHUB_OAUTH_CLIENT_ID,
        device_code: body.device_code,
        grant_type: 'urn:ietf:params:oauth:grant-type:device_code',
      }),
      cache: 'no-store',
    });
    const data = await response.json();
    if (data.error === 'authorization_pending') return json({ status: 'pending', interval: 5 });
    if (data.error === 'slow_down') return json({ status: 'pending', interval: 10 });
    if (data.error === 'expired_token') return json({ error: 'Device code expired.', code: 'expired' }, 410);
    if (data.error === 'access_denied') return json({ error: 'GitHub authorization was denied.', code: 'access_denied' }, 403);
    if (!response.ok || data.error || typeof data.access_token !== 'string' || data.access_token.length > 5000) {
      return json({ error: 'GitHub authorization could not be completed.', code: 'authorization_failed' }, 502);
    }

    const userResponse = await fetch('https://api.github.com/user', {
      headers: { Authorization: `Bearer ${data.access_token}`, Accept: 'application/vnd.github+json', 'X-GitHub-Api-Version': '2022-11-28' },
      cache: 'no-store',
    });
    if (!userResponse.ok) return json({ error: 'GitHub authorization could not be completed.', code: 'authorization_failed' }, 502);
    const user = await userResponse.json();
    if (!Number.isSafeInteger(user.id) || user.id <= 0 || typeof user.login !== 'string' ||
        user.login.length < 1 || user.login.length > 39 || !/^[a-zA-Z0-9-]+$/.test(user.login)) {
      return json({ error: 'GitHub authorization could not be completed.', code: 'authorization_failed' }, 502);
    }
    const sessionToken = await createSessionToken({ id: user.id, login: user.login });
    return json({ status: 'authorized', sessionToken, user: { login: user.login } });
  } catch {
    return json({ error: 'GitHub authorization could not be completed.', code: 'authorization_failed' }, 502);
  }
}
