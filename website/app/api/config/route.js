import { hasGithubAuth } from '../../../lib/auth.js';
import { json } from '../../../lib/http.js';

export const dynamic = 'force-dynamic';

export async function GET() {
  return json({ loginEnabled: hasGithubAuth() });
}
