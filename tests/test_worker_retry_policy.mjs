import assert from 'node:assert/strict';
import test from 'node:test';
import { MAX_WORKER_ATTEMPTS, shouldRetryWorkerFailure, workerResultPath } from '../website/lib/worker-retry.mjs';

test('retries the first two worker failures and ends after the third attempt', () => {
  assert.equal(MAX_WORKER_ATTEMPTS, 3);
  assert.equal(shouldRetryWorkerFailure(1), true);
  assert.equal(shouldRetryWorkerFailure(2), true);
  assert.equal(shouldRetryWorkerFailure(3), false);
});

test('does not retry invalid attempt values', () => {
  assert.equal(shouldRetryWorkerFailure(0), false);
  assert.equal(shouldRetryWorkerFailure(-1), false);
  assert.equal(shouldRetryWorkerFailure('1'), false);
});

test('uses a distinct result object for each attempt', () => {
  const id = '4fb21ee2-2dde-4bc0-a5a5-df9011c2a602';
  assert.equal(workerResultPath(id, 1), `results/${id}/attempt-1/EBOOT.PBP`);
  assert.notEqual(workerResultPath(id, 1), workerResultPath(id, 2));
  assert.throws(() => workerResultPath(id, 0));
});
