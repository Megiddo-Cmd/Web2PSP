import { readSession } from '../../../lib/auth.js';
import { json } from '../../../lib/http.js';

export const dynamic = 'force-dynamic';

export async function GET(request) {
  const user = await readSession(request);
  return json({ user: user ? { login: user.login } : null });
}
