import { NextResponse } from 'next/server';
import { createOAuthState, cookieOptions, getBaseUrl, hasGithubAuth, STATE_COOKIE } from '../../../../lib/auth.js';

export const dynamic = 'force-dynamic';

export async function GET(request) {
  if (!hasGithubAuth()) return NextResponse.redirect(new URL('/?auth_error=setup', request.url));
  const state = createOAuthState();
  const redirectUri = `${getBaseUrl(request)}/api/auth/callback`;
  const authorize = new URL('https://github.com/login/oauth/authorize');
  authorize.searchParams.set('client_id', process.env.GITHUB_OAUTH_CLIENT_ID);
  authorize.searchParams.set('redirect_uri', redirectUri);
  authorize.searchParams.set('scope', 'read:user');
  authorize.searchParams.set('state', state);
  const response = NextResponse.redirect(authorize);
  response.cookies.set(STATE_COOKIE, state, cookieOptions(10 * 60));
  return response;
}
