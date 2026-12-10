export const MAX_WORKER_ATTEMPTS = 3;

export function shouldRetryWorkerFailure(attempt) {
  return Number.isInteger(attempt) && attempt > 0 && attempt < MAX_WORKER_ATTEMPTS;
}

export function workerResultPath(id, attempt) {
  if (!Number.isInteger(attempt) || attempt < 1) throw new Error('worker attempt is required');
  return `results/${id}/attempt-${attempt}/EBOOT.PBP`;
}
