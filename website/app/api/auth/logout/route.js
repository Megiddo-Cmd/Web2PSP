import { NextResponse } from 'next/server';
import { cookieOptions, isSameOrigin, SESSION_COOKIE } from '../../../../lib/auth.js';

export const dynamic = 'force-dynamic';

export async function POST(request) {
  if (!isSameOrigin(request)) return Response.json({ error: '요청 출처가 올바르지 않습니다.' }, { status: 403 });
  const response = NextResponse.json({ ok: true }, { headers: { 'Cache-Control': 'no-store' } });
  response.cookies.set(SESSION_COOKIE, '', cookieOptions(0));
  return response;
}
