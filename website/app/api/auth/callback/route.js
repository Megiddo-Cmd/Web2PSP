import { NextResponse } from 'next/server';
import { cookieOptions, createSessionToken, cookieValue, getBaseUrl, hasGithubAuth, SESSION_COOKIE, STATE_COOKIE } from '../../../../lib/auth.js';

export const dynamic = 'force-dynamic';

export async function GET(request) {
  const url = new URL(request.url);
  const response = NextResponse.redirect(new URL('/', request.url));
  response.cookies.set(STATE_COOKIE, '', cookieOptions(0));
  const state = url.searchParams.get('state');
  const expectedState = cookieValue(request, STATE_COOKIE);
  const code = url.searchParams.get('code');
  if (url.searchParams.has('error') || !state || !expectedState || state.length > 200 || state !== expectedState || !code || code.length > 500 || !hasGithubAuth()) {
    response.headers.set('Location', new URL('/?auth_error=login', request.url).toString());
    return response;
  }

  try {
    const tokenResponse = await fetch('https://github.com/login/oauth/access_token', {
      method: 'POST',
      headers: { Accept: 'application/json', 'Content-Type': 'application/json' },
      body: JSON.stringify({
        client_id: process.env.GITHUB_OAUTH_CLIENT_ID,
        client_secret: process.env.GITHUB_OAUTH_CLIENT_SECRET,
        code,
        redirect_uri: `${getBaseUrl(request)}/api/auth/callback`,
        state,
      }),
      cache: 'no-store',
    });
    if (!tokenResponse.ok) throw new Error('OAuth token exchange failed');
    const tokenData = await tokenResponse.json();
    if (typeof tokenData.access_token !== 'string' || tokenData.access_token.length > 5000) throw new Error('OAuth token response invalid');

    const userResponse = await fetch('https://api.github.com/user', {
      headers: { Authorization: `Bearer ${tokenData.access_token}`, Accept: 'application/vnd.github+json', 'X-GitHub-Api-Version': '2022-11-28' },
      cache: 'no-store',
    });
    if (!userResponse.ok) throw new Error('GitHub user lookup failed');
    const user = await userResponse.json();
    if (!Number.isSafeInteger(user.id) || typeof user.login !== 'string' || user.login.length > 39) throw new Error('GitHub user profile invalid');

    const sessionToken = await createSessionToken({ id: user.id, login: user.login });
    response.cookies.set(SESSION_COOKIE, sessionToken, cookieOptions(12 * 60 * 60));
    return response;
  } catch {
    response.headers.set('Location', new URL('/?auth_error=login', request.url).toString());
    return response;
  }
}
