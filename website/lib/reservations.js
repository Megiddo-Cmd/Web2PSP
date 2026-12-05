export async function reserveFixedSlot({ paths, id, record, read, create, replace, isReusable }) {
  for (const pathname of paths) {
    const current = await read(pathname);
    if (current?.value?.id === id) return pathname;
    if (current && !isReusable(current.value)) continue;

    try {
      if (current) await replace(pathname, record, current.etag);
      else await create(pathname, record);
      return pathname;
    } catch (error) {
      const latest = await read(pathname).catch(() => null);
      if (latest?.value?.id === id) return pathname;
      if (!latest) throw error;
      if (current && latest.etag === current.etag) throw error;
    }
  }
  return null;
}
