import assert from 'node:assert/strict';
import { reserveFixedSlot } from '../website/lib/reservations.js';

function memoryStore() {
  const objects = new Map();
  let version = 0;
  return {
    objects,
    read: async (path) => {
      const item = objects.get(path);
      return item ? { value: structuredClone(item.value), etag: item.etag } : null;
    },
    create: async (path, value) => {
      if (objects.has(path)) throw new Error('already exists');
      objects.set(path, { value: structuredClone(value), etag: String(++version) });
    },
    replace: async (path, value, etag) => {
      const current = objects.get(path);
      if (!current || current.etag !== etag) throw new Error('etag mismatch');
      objects.set(path, { value: structuredClone(value), etag: String(++version) });
    },
  };
}

async function reserveMany({ count, capacity, isReusable = () => false }) {
  const store = memoryStore();
  const paths = Array.from({ length: capacity }, (_, index) => `slots/${index}.json`);
  const result = await Promise.all(Array.from({ length: count }, (_, index) => {
    const id = `request-${index}`;
    return reserveFixedSlot({
      paths,
      id,
      record: { id, createdAt: new Date().toISOString() },
      read: store.read,
      create: store.create,
      replace: store.replace,
      isReusable,
    });
  }));
  return { store, result };
}

const full = await reserveMany({ count: 32, capacity: 10 });
assert.equal(full.result.filter(Boolean).length, 10, 'concurrent requests must not reserve more than the fixed capacity');
assert.equal(new Set(full.result.filter(Boolean)).size, 10, 'each successful request must own a distinct slot');
assert.equal(full.store.objects.size, 10, 'the backing store must contain exactly the allowed number of slots');

const daily = await reserveMany({ count: 8, capacity: 3 });
assert.equal(daily.result.filter(Boolean).length, 3, 'daily reservations must enforce a three-request limit');

const retryStore = memoryStore();
const options = {
  paths: ['slots/0.json', 'slots/1.json'],
  id: 'same-request',
  record: { id: 'same-request', createdAt: new Date().toISOString() },
  read: retryStore.read,
  create: retryStore.create,
  replace: retryStore.replace,
  isReusable: () => false,
};
const first = await reserveFixedSlot(options);
const retry = await reserveFixedSlot(options);
assert.equal(retry, first, 'retries for the same request must return its existing reservation');
assert.equal(retryStore.objects.size, 1, 'idempotent retries must not consume an extra slot');

const expiredStore = memoryStore();
expiredStore.objects.set('slots/0.json', {
  value: { id: 'old-request', createdAt: '2020-01-01T00:00:00.000Z' },
  etag: 'old-etag',
});
const reclaimed = await reserveFixedSlot({
  paths: ['slots/0.json'],
  id: 'new-request',
  record: { id: 'new-request', createdAt: '2026-12-05T00:00:00.000Z' },
  read: expiredStore.read,
  create: expiredStore.create,
  replace: expiredStore.replace,
  isReusable: (value) => Date.parse(value.createdAt) < Date.parse('2026-12-04T00:00:00.000Z'),
});
assert.equal(reclaimed, 'slots/0.json', 'expired daily reservations must be reclaimable');
assert.equal((await expiredStore.read(reclaimed)).value.id, 'new-request');

console.log('Reservation concurrency tests passed.');
