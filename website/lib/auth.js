import { createHmac, randomBytes } from 'node:crypto';
import { isIP } from 'node:net';
import { SignJWT, jwtVerify } from 'jose';

export const STATE_COOKIE = process.env.NODE_ENV === 'production' ? '__Host-w2psp_oauth_state' : 'w2psp_oauth_state';
export const SESSION_COOKIE = process.env.NODE_ENV === 'production' ? '__Host-w2psp_session' : 'w2psp_session';
const SESSION_ISSUER = 'urn:web2psp:portal';
const SESSION_AUDIENCE = 'web2psp-portal';

function secretKey() {
  const secret = process.env.GITHUB_OAUTH_CLIENT_SECRET;
  if (!secret || secret.length < 20) throw new Error('GitHub OAuth is not configured');
  return new TextEncoder().encode(secret);
}

export function hasGithubAuth() {
  return Boolean(process.env.GITHUB_OAUTH_CLIENT_ID && process.env.GITHUB_OAUTH_CLIENT_SECRET);
}

export function createOAuthState() {
  return randomBytes(32).toString('base64url');
}

export function cookieValue(request, name) {
  const cookieHeader = request.headers.get('cookie') || '';
  for (const piece of cookieHeader.split(';')) {
    const [key, ...value] = piece.trim().split('=');
    if (key === name) return value.join('=');
  }
  return null;
}

export async function createSessionToken(user) {
  return new SignJWT({ login: user.login })
    .setProtectedHeader({ alg: 'HS256', typ: 'JWT' })
    .setIssuer(SESSION_ISSUER)
    .setAudience(SESSION_AUDIENCE)
    .setSubject(String(user.id))
    .setIssuedAt()
    .setExpirationTime('12h')
    .sign(secretKey());
}

export async function createGuestSessionToken(userId) {
  return new SignJWT({ login: 'anonymous', type: 'guest' })
    .setProtectedHeader({ alg: 'HS256', typ: 'JWT' })
    .setIssuer(SESSION_ISSUER)
    .setAudience(SESSION_AUDIENCE)
    .setSubject(String(userId))
    .setIssuedAt()
    .setExpirationTime('7d')
    .sign(secretKey());
}

export async function readGuestCookieSession(request) {
  const token = cookieValue(request, SESSION_COOKIE);
  if (!token) return null;
  try {
    const { payload } = await jwtVerify(token, secretKey(), {
      issuer: SESSION_ISSUER,
      audience: SESSION_AUDIENCE,
      algorithms: ['HS256'],
      clockTolerance: 5,
    });
    if (payload.type !== 'guest' || !payload.sub || !/^\d+$/.test(payload.sub) || payload.login !== 'anonymous') return null;
    return { id: payload.sub, login: 'anonymous', type: 'guest' };
  } catch {
    return null;
  }
}

export function anonymousIpHash(request) {
  const forwarded = request.headers.get('x-forwarded-for');
  const forwardedIp = forwarded?.split(',')[0]?.trim();
  const realIp = request.headers.get('x-real-ip')?.trim();
  const ip = forwardedIp && isIP(forwardedIp) ? forwardedIp : realIp && isIP(realIp) ? realIp : null;
  if (!ip) return null;
  return createHmac('sha256', secretKey()).update(ip).digest('hex');
}

export async function readSession(request) {
  const authorization = request.headers.get('authorization');
  const hasBearer = authorization !== null && /^Bearer(?:\s|$)/i.test(authorization);
  const token = hasBearer
    ? authorization.replace(/^Bearer(?:\s+|$)/i, '').trim()
    : cookieValue(request, SESSION_COOKIE);
  if (!token) return null;
  try {
    const { payload } = await jwtVerify(token, secretKey(), {
      issuer: SESSION_ISSUER,
      audience: SESSION_AUDIENCE,
      algorithms: ['HS256'],
      clockTolerance: 5,
    });
    if (!payload.sub || !/^\d+$/.test(payload.sub) || typeof payload.login !== 'string') return null;
    return { id: payload.sub, login: payload.login, ...(payload.type === 'guest' ? { type: 'guest' } : {}) };
  } catch {
    return null;
  }
}

export function cookieOptions(maxAge, secure = process.env.NODE_ENV === 'production') {
  return { httpOnly: true, secure, sameSite: 'lax', path: '/', maxAge };
}

export function isSameOrigin(request) {
  const origin = request.headers.get('origin');
  if (!origin) return false;
  try {
    return new URL(origin).origin === new URL(request.url).origin;
  } catch {
    return false;
  }
}

export function getBaseUrl(request) {
  const configured = process.env.NEXT_PUBLIC_SITE_URL;
  if (configured) return configured.replace(/\/$/, '');
  if (process.env.VERCEL_PROJECT_PRODUCTION_URL) return `https://${process.env.VERCEL_PROJECT_PRODUCTION_URL}`;
  const host = process.env.VERCEL_URL;
  if (host && process.env.NODE_ENV === 'production') return `https://${host}`;
  return new URL(request.url).origin;
}
