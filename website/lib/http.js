import { isSameOrigin } from './auth.js';

export function json(data, status = 200) {
  return Response.json(data, {
    status,
    headers: { 'Cache-Control': 'no-store, max-age=0', 'X-Content-Type-Options': 'nosniff' },
  });
}

export function requireSameOrigin(request) {
  const authorization = request.headers.get('authorization') || '';
  if (/^Bearer\s+\S+/i.test(authorization)) return true;
  return isSameOrigin(request);
}

export function validSubmissionId(id) {
  return typeof id === 'string' && /^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/i.test(id);
}

export async function parseSmallJson(request, maximumBytes = 16 * 1024) {
  const length = Number(request.headers.get('content-length') || 0);
  if (length > maximumBytes) throw new Error('Request is too large');
  const text = await request.text();
  if (new TextEncoder().encode(text).byteLength > maximumBytes) throw new Error('Request is too large');
  return JSON.parse(text);
}
