import { spawnSync } from 'node:child_process';
import { createWriteStream, existsSync, openSync, closeSync, chmodSync, statSync, readFileSync, mkdirSync, mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { pipeline } from 'node:stream/promises';
import { Readable } from 'node:stream';
import { TransformStream } from 'node:stream/web';

const MAX_INPUT = 50 * 1024 * 1024;
const MAX_OUTPUT = 100 * 1024 * 1024;
const PORTAL = (process.env.PORTAL_URL || '').replace(/\/$/, '');
const SOURCE = process.env.WORKER_SOURCE || process.cwd();
const SAFE_ID = /^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/i;

function fail(message) {
  console.error(message);
  process.exitCode = 1;
}

async function oidcToken() {
  const requestUrl = process.env.ACTIONS_ID_TOKEN_REQUEST_URL;
  const requestToken = process.env.ACTIONS_ID_TOKEN_REQUEST_TOKEN;
  if (!requestUrl || !requestToken) throw new Error('OIDC is unavailable');
  const url = new URL(requestUrl);
  url.searchParams.set('audience', 'web2psp-porting-portal');
  const response = await fetch(url, { headers: { Authorization: `Bearer ${requestToken}` }, cache: 'no-store' });
  if (!response.ok) throw new Error('OIDC request failed');
  const body = await response.json();
  if (typeof body.value !== 'string' || body.value.length < 100) throw new Error('OIDC response invalid');
  return body.value;
}

async function api(pathname, payload) {
  const token = await oidcToken();
  const response = await fetch(`${PORTAL}${pathname}`, {
    method: 'POST',
    headers: { Authorization: `Bearer ${token}`, 'Content-Type': 'application/json' },
    body: JSON.stringify(payload || {}),
    cache: 'no-store',
  });
  let result = null;
  try { result = await response.json(); } catch { /* the portal or edge may return a non-JSON error */ }
  if (!response.ok) {
    const stage = typeof result?.stage === 'string' && /^[a-z0-9_]{1,48}$/.test(result.stage)
      ? `; stage=${result.stage}`
      : '';
    throw new Error(`portal request failed (${response.status}) at ${pathname}${stage}`);
  }
  if (!result || typeof result !== 'object' || Array.isArray(result)) {
    throw new Error(`portal response was not valid JSON at ${pathname}`);
  }
  return result;
}

function dockerEnv(workspace) {
  return {
    PATH: process.env.PATH || '/usr/bin:/bin',
    HOME: workspace,
    LANG: 'C.UTF-8',
    DOCKER_HOST: process.env.DOCKER_HOST || 'unix:///var/run/docker.sock',
  };
}

function runQuiet(command, args, logPath, workspace) {
  const fd = openSync(logPath, 'w', 0o600);
  try {
    const result = spawnSync(command, args, { env: dockerEnv(workspace), stdio: ['ignore', fd, fd] });
    if (result.error) {
      const code = typeof result.error.code === 'string' && /^[A-Z0-9_]{1,24}$/.test(result.error.code) ? result.error.code : 'unknown';
      throw new Error(`trusted container command could not start (${code})`);
    }
    if (result.status !== 0) {
      const outcome = Number.isInteger(result.status)
        ? `exit ${result.status}`
        : `signal ${/^[A-Z0-9]+$/.test(result.signal || '') ? result.signal : 'unknown'}`;
      throw new Error(`trusted container command failed (${outcome})`);
    }
  } finally {
    closeSync(fd);
  }
}

async function downloadToFile(url, destination) {
  const response = await fetch(url, { cache: 'no-store', redirect: 'error' });
  if (!response.ok || !response.body) throw new Error('private ZIP download failed');
  const length = Number(response.headers.get('content-length') || 0);
  if (length > MAX_INPUT) throw new Error('ZIP size is over the maximum');
  let received = 0;
  const limiter = new TransformStream({
    transform(chunk, controller) {
      received += chunk.byteLength;
      if (received > MAX_INPUT) throw new Error('ZIP size is over the maximum');
      controller.enqueue(chunk);
    },
  });
  await pipeline(Readable.fromWeb(response.body.pipeThrough(limiter)), createWriteStream(destination, { mode: 0o644, flags: 'wx' }));
  if (received < 22) throw new Error('ZIP is too small');
  chmodSync(destination, 0o644);
}

function validateOutput(file) {
  if (!existsSync(file)) throw new Error('build result is missing');
  const stat = statSync(file);
  if (!stat.isFile() || stat.size < 4 || stat.size > MAX_OUTPUT) throw new Error('build result size is invalid');
  const bytes = readFileSync(file);
  if (!bytes.subarray(0, 4).equals(Buffer.from([0x00, 0x50, 0x42, 0x50]))) throw new Error('build result is not a PBP');
  return bytes;
}

function safeCommandOutcome(error) {
  if (!(error instanceof Error)) return '';
  const outcome = error.message.match(/^trusted container command (?:failed|could not start) \((exit \d+|signal [A-Z0-9]+|[A-Z0-9_]{1,24})\)$/)?.[1];
  return outcome ? ` (${outcome})` : '';
}

async function main() {
  if (!/^https:\/\//.test(PORTAL)) throw new Error('PORTAL_URL must be HTTPS');
  const job = await api('/api/worker/claim', {});
  if (!job || !job.id) {
    console.log('No pending Web2PSP build job.');
    return;
  }
  if (!SAFE_ID.test(job.id) || typeof job.inputUrl !== 'string' || typeof job.outputUrl !== 'string' || !Number.isInteger(job.leaseAttempt) || job.leaseAttempt < 1) {
    throw new Error('worker claim response is invalid');
  }

  let work;
  let stage = 'prepare_workspace';
  let terminalFailure = false;
  try {
    work = mkdtempSync(path.join(process.env.RUNNER_TEMP || tmpdir(), 'web2psp-job-'));
    chmodSync(work, 0o777);
    const imageTag = `web2psp-pspdev:${(process.env.GITHUB_SHA || 'local').slice(0, 12)}`;
    const dockerLog = path.join(work, 'container.log');
    const inputPath = path.join(work, 'input.zip');
    const resultPath = path.join(work, 'result', 'EBOOT.PBP');
    mkdirSync(path.join(work, 'result'), { recursive: true, mode: 0o777 });
    chmodSync(path.join(work, 'result'), 0o777);

    // Build trusted tooling before placing the applicant's ZIP anywhere in the worker workspace.
    stage = 'build_image';
    console.log('Building trusted PSPDEV worker image.');
    await runQuiet('docker', ['build', '--pull', '--file', 'worker/Dockerfile', '--tag', imageTag, 'worker'], dockerLog, work);
    stage = 'download_zip';
    console.log('Downloading private submission ZIP to the ephemeral runner.');
    await downloadToFile(job.inputUrl, inputPath);

    const args = [
      'run', '--rm', '--pull=never', '--network=none', '--read-only',
      '--cap-drop=ALL', '--security-opt=no-new-privileges', '--pids-limit=128',
      '--memory=4g', '--cpus=2', '--ulimit', 'nofile=1024:1024',
      '--tmpfs', '/tmp:rw,noexec,nosuid,size=256m,mode=1777',
      '--user', '65534:65534',
      '--mount', `type=bind,src=${SOURCE},dst=/src,readonly`,
      '--mount', `type=bind,src=${work},dst=/work,rw`,
      imageTag,
      '/bin/sh', '/src/worker/build-submission.sh', '/work/input.zip', '/work',
    ];
    stage = 'docker_run';
    console.log('Running isolated offline build container.');
    try {
      await runQuiet('docker', args, dockerLog, work);
    } catch (error) {
      const marker = path.join(work, 'failure-code');
      if (existsSync(marker)) {
        const candidate = readFileSync(marker, 'utf8').trim();
        if (['invalid_zip', 'offline_unsupported', 'build_failed'].includes(candidate)) {
          await api('/api/worker/fail', { id: job.id, code: candidate, leaseAttempt: job.leaseAttempt });
          terminalFailure = true;
          throw new Error(`submission ${candidate}`);
        }
      }
      throw error;
    }

    stage = 'validate_output';
    console.log('Validating generated PBP output.');
    const bytes = validateOutput(resultPath);
    stage = 'upload_result';
    console.log('Uploading private PBP result.');
    const uploadResponse = await fetch(job.outputUrl, {
      method: 'PUT',
      headers: { 'Content-Type': 'application/octet-stream' },
      body: bytes,
    });
    if (!uploadResponse.ok) throw new Error('private build result upload failed');
    stage = 'mark_complete';
    await api('/api/worker/complete', { id: job.id, leaseAttempt: job.leaseAttempt });
    console.log('One Web2PSP offline build completed.');
  } catch (error) {
    if (terminalFailure) throw error;
    let recovery = 'lease fallback';
    try {
      const result = await api('/api/worker/retry', { id: job.id, leaseAttempt: job.leaseAttempt });
      if (result.status === 'queued') recovery = 'retry queued';
      else if (result.status === 'failed') recovery = 'retry limit reached; marked failed';
    } catch { /* the existing lease remains the fallback if the portal cannot record a retry */ }
    throw new Error(`worker task failed at ${stage}${safeCommandOutcome(error)}; ${recovery}`);
  } finally {
    if (work) rmSync(work, { recursive: true, force: true });
  }
}

main().catch((error) => {
  fail(error instanceof Error ? error.message : 'worker error');
});
