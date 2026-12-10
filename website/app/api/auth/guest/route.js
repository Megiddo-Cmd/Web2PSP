import { NextResponse } from 'next/server';
import { randomBytes } from 'node:crypto';
import { anonymousIpHash, cookieOptions, createGuestSessionToken, isSameOrigin, readGuestCookieSession, SESSION_COOKIE } from '../../../../lib/auth.js';
import { json } from '../../../../lib/http.js';

export const dynamic = 'force-dynamic';

export async function POST(request) {
  if (!isSameOrigin(request)) return json({ error: '요청 출처가 올바르지 않습니다.' }, 403);

  const existing = await readGuestCookieSession(request);
  if (existing) return json({ user: { login: 'anonymous' } });

  try {
    if (!anonymousIpHash(request)) return json({ error: '요청을 확인할 수 없어 익명 세션을 만들 수 없습니다.' }, 503);
  } catch {
    return json({ error: '익명 세션 서비스가 설정되지 않았습니다.' }, 503);
  }

  try {
    const userId = BigInt(`0x${randomBytes(16).toString('hex')}`).toString(10);
    const token = await createGuestSessionToken(userId);
    const response = NextResponse.json({ user: { login: 'anonymous' } }, {
      headers: { 'Cache-Control': 'no-store, max-age=0', 'X-Content-Type-Options': 'nosniff' },
    });
    response.cookies.set(SESSION_COOKIE, token, cookieOptions(7 * 24 * 60 * 60));
    return response;
  } catch {
    return json({ error: '익명 세션을 만들지 못했습니다.' }, 503);
  }
}
