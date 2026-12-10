export function getBlobEtag(result) {
  const etag = result?.blob?.etag;
  return typeof etag === 'string' && etag.length > 0 ? etag : null;
}
