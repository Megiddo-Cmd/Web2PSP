import { hasGithubAuth } from '../../../../../lib/auth.js';
import { json, parseSmallJson } from '../../../../../lib/http.js';

export const dynamic = 'force-dynamic';

export async function POST(request) {
  if (!hasGithubAuth()) return json({ error: 'GitHub sign-in is unavailable.', code: 'oauth_unconfigured' }, 503);
  try {
    const body = await parseSmallJson(request, 1024);
    if (!body || typeof body !== 'object' || Array.isArray(body) || Object.keys(body).length !== 0) {
      return json({ error: 'Invalid request.', code: 'invalid_request' }, 400);
    }
    const response = await fetch('https://github.com/login/device/code', {
      method: 'POST',
      headers: { Accept: 'application/json', 'Content-Type': 'application/json' },
      body: JSON.stringify({ client_id: process.env.GITHUB_OAUTH_CLIENT_ID, scope: 'read:user' }),
      cache: 'no-store',
    });
    if (!response.ok) return json({ error: 'Could not start GitHub sign-in.', code: 'device_flow_unavailable' }, 502);
    const data = await response.json();
    if (typeof data.device_code !== 'string' || data.device_code.length > 5000 ||
        typeof data.user_code !== 'string' || data.user_code.length > 50 ||
        data.verification_uri !== 'https://github.com/login/device' ||
        !Number.isInteger(data.expires_in) || data.expires_in < 1 ||
        !Number.isInteger(data.interval) || data.interval < 1) {
      return json({ error: 'Could not start GitHub sign-in.', code: 'device_flow_unavailable' }, 502);
    }
    return json({
      device_code: data.device_code,
      user_code: data.user_code,
      verification_uri: data.verification_uri,
      expires_in: data.expires_in,
      interval: data.interval,
    });
  } catch {
    return json({ error: 'Could not start GitHub sign-in.', code: 'device_flow_unavailable' }, 502);
  }
}
