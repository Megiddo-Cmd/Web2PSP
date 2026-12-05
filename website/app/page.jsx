'use client';

import { useCallback, useEffect, useState } from 'react';

const CONSENT_VERSION = '2026-12-05-v1';
const MAX_BYTES = 50 * 1024 * 1024;

function formatDate(value) {
  try {
    return new Intl.DateTimeFormat('ko-KR', { dateStyle: 'medium', timeStyle: 'short' }).format(new Date(value));
  } catch {
    return '—';
  }
}

function statusLabel(status) {
  return ({
    awaiting_upload: 'ZIP 업로드 대기',
    queued: '빌드 대기',
    building: '오프라인 빌드 중',
    completed: '빌드 완료',
    failed: '빌드 실패',
  })[status] || '상태 확인 중';
}

export default function Home() {
  const [session, setSession] = useState(null);
  const [ready, setReady] = useState(false);
  const [loginEnabled, setLoginEnabled] = useState(false);
  const [items, setItems] = useState([]);
  const [retryFiles, setRetryFiles] = useState({});
  const [projectName, setProjectName] = useState('');
  const [projectUrl, setProjectUrl] = useState('');
  const [description, setDescription] = useState('');
  const [file, setFile] = useState(null);
  const [consents, setConsents] = useState({ nonCommercial: false, nonSensitive: false, providerTerms: false, rights: false });
  const [busy, setBusy] = useState(false);
  const [notice, setNotice] = useState('');
  const refresh = useCallback(async () => {
    try {
      const [response, configResponse] = await Promise.all([
        fetch('/api/session', { cache: 'no-store' }),
        fetch('/api/config', { cache: 'no-store' }),
      ]);
      const data = await response.json();
      const config = await configResponse.json();
      setLoginEnabled(config.loginEnabled === true);
      setSession(data.user || null);
      if (data.user) {
        const listResponse = await fetch('/api/submissions', { cache: 'no-store' });
        const listData = await listResponse.json();
        setItems(Array.isArray(listData.submissions) ? listData.submissions : []);
      } else {
        setItems([]);
      }
    } catch {
      setNotice('서비스 상태를 확인할 수 없습니다. 잠시 후 다시 시도해 주세요.');
    } finally {
      setReady(true);
    }
  }, []);

  useEffect(() => { refresh(); }, [refresh]);
  useEffect(() => {
    const params = new URLSearchParams(window.location.search);
    const authError = params.get('auth_error');
    if (authError) {
      setNotice(authError === 'setup' ? '관리자 설정이 아직 완료되지 않아 GitHub 로그인을 사용할 수 없습니다.' : 'GitHub 로그인에 실패했습니다. 다시 시도해 주세요.');
      window.history.replaceState({}, '', '/');
    }
  }, []);

  async function submit(event) {
    event.preventDefault();
    setNotice('');
    if (!session) return setNotice('먼저 GitHub로 로그인해 주세요.');
    if (!file) return setNotice('프로젝트 ZIP 파일을 선택해 주세요.');
    if (!file.name.toLowerCase().endsWith('.zip')) return setNotice('확장자가 .zip인 파일만 업로드할 수 있습니다.');
    if (file.size > MAX_BYTES) return setNotice('ZIP 파일은 50MB 이하여야 합니다.');
    if (!Object.values(consents).every(Boolean)) return setNotice('접수 조건 네 가지에 모두 동의해 주세요.');
    setBusy(true);
    try {
      const createdResponse = await fetch('/api/submissions', {
        method: 'POST', headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({
          projectName, projectUrl, description, consentVersion: CONSENT_VERSION, consents,
        }),
      });
      const created = await createdResponse.json();
      if (!createdResponse.ok) throw new Error(created.error || '신청을 만들지 못했습니다.');

      const tokenResponse = await fetch(`/api/submissions/${created.id}/upload`, { method: 'POST' });
      const tokenData = await tokenResponse.json();
      if (!tokenResponse.ok) throw new Error(tokenData.error || '업로드 권한을 발급하지 못했습니다.');

      const uploadResponse = await fetch(tokenData.uploadUrl, {
        method: 'PUT', headers: { 'Content-Type': 'application/zip' }, body: file,
      });
      if (!uploadResponse.ok) throw new Error('ZIP 업로드에 실패했습니다. 파일을 다시 선택해 주세요.');

      const finishResponse = await fetch(`/api/submissions/${created.id}/finish`, { method: 'POST' });
      const finished = await finishResponse.json();
      if (!finishResponse.ok) throw new Error(finished.error || '접수 상태를 저장하지 못했습니다.');

      setNotice('접수가 완료되었습니다. GitHub Actions worker가 주기적으로 확인하므로 빌드 시작까지 지연될 수 있습니다.');
      setProjectName(''); setProjectUrl(''); setDescription(''); setFile(null);
      setConsents({ nonCommercial: false, nonSensitive: false, providerTerms: false, rights: false });
      const input = document.getElementById('zip-file');
      if (input) input.value = '';
      await refresh();
    } catch (error) {
      setNotice(error instanceof Error ? error.message : '접수 중 문제가 발생했습니다.');
      await refresh();
    } finally {
      setBusy(false);
    }
  }

  async function refreshSubmission(id) {
    try {
      const response = await fetch(`/api/submissions/${id}`, { cache: 'no-store' });
      const data = await response.json();
      if (response.ok) setItems((old) => old.map((item) => item.id === id ? data.submission : item));
    } catch { /* keep the last displayed status */ }
  }

  async function repairQueue(id) {
    setBusy(true);
    setNotice('대기열 등록 상태를 복구하는 중…');
    try {
      const response = await fetch(`/api/submissions/${id}/finish`, { method: 'POST' });
      const data = await response.json();
      if (!response.ok) throw new Error(data.error || '대기열 등록을 복구하지 못했습니다.');
      setNotice('대기열 등록을 확인했습니다. worker가 주기적으로 신청을 확인합니다.');
      await refreshSubmission(id);
    } catch (error) {
      setNotice(error instanceof Error ? error.message : '대기열 등록을 복구하지 못했습니다.');
    } finally {
      setBusy(false);
    }
  }

  async function resumeSubmission(id) {
    setBusy(true);
    setNotice('기존 업로드를 확인하고 신청을 복구하는 중…');
    try {
      let finishResponse = await fetch(`/api/submissions/${id}/finish`, { method: 'POST' });
      let finished = await finishResponse.json();
      if (finishResponse.ok) {
        setNotice('신청 상태를 복구했습니다. worker가 주기적으로 신청을 확인합니다.');
        await refreshSubmission(id);
        return;
      }
      if (finished.code === 'queue_full') throw new Error(finished.error || '대기열이 가득 찼습니다. 나중에 다시 시도해 주세요.');
      if (!['upload_missing', 'invalid_upload'].includes(finished.code)) throw new Error(finished.error || '신청 상태를 복구하지 못했습니다.');

      const retryFile = retryFiles[id];
      if (!retryFile) throw new Error('ZIP이 확인되지 않습니다. 이 신청에 사용할 ZIP을 선택한 뒤 다시 눌러 주세요.');
      if (!retryFile.name.toLowerCase().endsWith('.zip') || retryFile.size > MAX_BYTES) throw new Error('다시 선택한 ZIP은 확장자가 .zip이고 50MB 이하여야 합니다.');

      const tokenResponse = await fetch(`/api/submissions/${id}/upload`, { method: 'POST' });
      const tokenData = await tokenResponse.json();
      if (!tokenResponse.ok) throw new Error(tokenData.error || '업로드 권한을 발급하지 못했습니다.');
      const uploadResponse = await fetch(tokenData.uploadUrl, {
        method: 'PUT', headers: { 'Content-Type': 'application/zip' }, body: retryFile,
      });
      if (!uploadResponse.ok) throw new Error('ZIP 재업로드에 실패했습니다. 다시 시도해 주세요.');

      finishResponse = await fetch(`/api/submissions/${id}/finish`, { method: 'POST' });
      finished = await finishResponse.json();
      if (!finishResponse.ok) throw new Error(finished.error || '업로드 후 접수 상태를 저장하지 못했습니다.');
      setRetryFiles((old) => { const next = { ...old }; delete next[id]; return next; });
      setNotice('접수를 복구했습니다. GitHub Actions worker가 주기적으로 확인합니다.');
      await refreshSubmission(id);
    } catch (error) {
      setNotice(error instanceof Error ? error.message : '신청을 복구하지 못했습니다.');
    } finally {
      setBusy(false);
    }
  }

  async function logout() {
    await fetch('/api/auth/logout', { method: 'POST' });
    setSession(null); setItems([]); setNotice('로그아웃했습니다.');
  }

  return (
    <main className="shell">
      <header className="topbar">
        <a className="brand" href="/" aria-label="Web2PSP 홈"><span className="brand-mark">W</span><span>Web2PSP<span className="brand-light"> / PORTING</span></span></a>
        {session ? <div className="account"><span className="user-dot" />@{session.login}<button className="text-button" onClick={logout}>로그아웃</button></div> : null}
      </header>

      <section className="hero">
        <div className="hero-copy">
          <p className="eyebrow"><span className="pulse" /> COMMUNITY PORTING INTAKE</p>
          <h1>웹 프로젝트를<br /><em>PSP에서 실행</em>해 보세요.</h1>
          <p className="hero-text">Web2PSP의 오프라인 변환 파이프라인으로 비상업적 프로젝트를 접수합니다. ZIP은 비공개 저장소에 보관되고 격리된 빌드 worker에서 처리됩니다.</p>
          <div className="hero-tags"><span>480 × 272 고정 화면</span><span>오프라인 전용 빌드</span><span>7일 후 자동 삭제</span></div>
        </div>
        <div className="hero-card" aria-label="지원 경로">
          <div className="card-label">BUILD PROFILE</div>
          <div className="profile-line"><span className="profile-icon">01</span><div><b>프로젝트 검사</b><small>서버·WebSocket·원격 스크립트 차단</small></div><span className="check">✓</span></div>
          <div className="profile-line"><span className="profile-icon">02</span><div><b>격리된 변환</b><small>네트워크 없는 PSPDEV 컨테이너</small></div><span className="check">✓</span></div>
          <div className="profile-line"><span className="profile-icon">03</span><div><b>EBOOT.PBP 결과</b><small>신청자에게만 단기 다운로드 링크</small></div><span className="check">✓</span></div>
          <div className="card-foot"><span>SAFE PATH</span><span>--offline</span></div>
        </div>
      </section>

      <section className="notice-grid" aria-label="접수 안내">
        <article className="notice-card"><span className="notice-index">01 / 대상</span><h2>비상업적·비민감 자료만</h2><p>개인정보, 비공개 소스, 영업비밀 또는 제3자 권리를 침해하는 파일은 제출하지 마세요.</p></article>
        <article className="notice-card"><span className="notice-index">02 / 제한</span><h2>오프라인 경로만 지원</h2><p>`server/`, WebSocket, 원격/CDN 스크립트를 사용하는 프로젝트는 자동 빌드가 거부됩니다.</p></article>
        <article className="notice-card"><span className="notice-index">03 / 보관</span><h2>짧은 보관 기간</h2><p>ZIP과 빌드 결과물은 비공개 Blob에 보관되고 각각 업로드 후 7일 TTL로 삭제됩니다.</p></article>
      </section>

      <section className="workspace">
        <div className="section-heading"><div><p className="eyebrow">PORTING REQUEST</p><h2>포팅 신청</h2></div><span className="step-pill">STEP 1—3</span></div>
        {!ready ? <div className="panel loading">로그인 상태 확인 중…</div> : !session ? (
          <div className="panel sign-in-panel">
            <div className="panel-icon">↗</div><div><h3>GitHub로 신청자 확인</h3><p>메일 주소나 이름은 요청하지 않습니다. GitHub의 공개 사용자 ID만 소유권 확인용으로 사용합니다.</p></div>
            {loginEnabled ? <a className="primary-button" href="/api/auth/login">GitHub로 로그인 <span>→</span></a> : <span className="disabled-button">로그인 설정 대기 중</span>}
          </div>
        ) : (
          <form className="panel request-form" onSubmit={submit}>
            <div className="form-grid">
              <label className="field"><span>프로젝트 이름 <b>*</b></span><input value={projectName} onChange={(e) => setProjectName(e.target.value)} maxLength={80} required placeholder="예: My Web Game" /></label>
              <label className="field"><span>공개 프로젝트 링크 <small>선택</small></span><input value={projectUrl} onChange={(e) => setProjectUrl(e.target.value)} maxLength={300} type="url" placeholder="https://github.com/…" /></label>
            </div>
            <label className="field"><span>간단한 설명 <b>*</b></span><textarea value={description} onChange={(e) => setDescription(e.target.value)} maxLength={1200} required rows={4} placeholder="프로젝트의 실행 방법이나 포팅 시 참고할 점을 적어 주세요. 비밀 정보는 포함하지 마세요." /></label>
            <label className="dropzone" htmlFor="zip-file"><span className="upload-icon">↑</span><span><b>{file ? file.name : '프로젝트 ZIP을 선택하세요'}</b><small>{file ? `${(file.size / 1024 / 1024).toFixed(1)} MB` : '50 MB 이하 · 프로젝트 루트에 index.html 포함'}</small></span><span className="choose-button">파일 선택</span><input id="zip-file" type="file" accept=".zip,application/zip" onChange={(e) => setFile(e.target.files?.[0] || null)} /></label>
            <div className="consent-box">
              <div className="consent-title"><span className="shield">◇</span><div><b>접수 전 확인이 필요합니다</b><small>비상업적 테스트 접수 · 동의 내용은 신청 기록에 저장됩니다.</small></div></div>
              <label className="check-row"><input type="checkbox" checked={consents.nonCommercial} onChange={(e) => setConsents({ ...consents, nonCommercial: e.target.checked })} /><span>제출 자료가 비상업적 포팅 테스트 용도이며, 개인정보·민감정보·비밀 자료를 포함하지 않음을 확인합니다.</span></label>
              <label className="check-row"><input type="checkbox" checked={consents.providerTerms} onChange={(e) => setConsents({ ...consents, providerTerms: e.target.checked })} /><span>Vercel Hobby 약관상 제출 콘텐츠가 서비스 제공·개선 및 AI/ML 학습에 사용되거나 제3자와 공유될 수 있음을 이해하고 동의합니다.</span></label>
              <label className="check-row"><input type="checkbox" checked={consents.rights} onChange={(e) => setConsents({ ...consents, rights: e.target.checked })} /><span>해당 프로젝트를 제출할 권한이 있고, 처리에 필요한 범위에서 복제·검사·빌드하는 데 동의합니다.</span></label>
              <label className="check-row"><input type="checkbox" checked={consents.nonSensitive} onChange={(e) => setConsents({ ...consents, nonSensitive: e.target.checked })} /><span>업로드 ZIP이 50 MB 이하이며, 서버/네트워크 기능 없이 오프라인 빌드가 가능한 프로젝트임을 확인합니다.</span></label>
            </div>
            <button className="primary-button submit-button" type="submit" disabled={busy}>{busy ? '안전하게 업로드 중…' : '동의하고 포팅 신청'} <span>→</span></button>
          </form>
        )}
        {notice ? <p className="status-note" role="status">{notice}</p> : null}
      </section>

      {session ? <section className="workspace submissions"><div className="section-heading"><div><p className="eyebrow">YOUR REQUESTS</p><h2>내 신청 내역</h2></div><button className="refresh-button" onClick={refresh}>새로고침 ↻</button></div>
        {items.length === 0 ? <div className="empty-state">아직 신청 내역이 없습니다.</div> : <div className="submission-list">{items.map((item) => <article className="submission-row" key={item.id}><div><h3>{item.projectName}</h3><p>신청 {formatDate(item.createdAt)} · 자동 삭제 예정 {formatDate(item.expiresAt)}</p></div><span className={`status status-${item.status}`}>{statusLabel(item.status)}</span><div className="row-actions">{item.status === 'completed' && item.downloadUrl ? <a className="download-button" href={item.downloadUrl}>EBOOT.PBP 받기 ↓</a> : null}{item.status === 'awaiting_upload' ? <><input type="file" accept=".zip,application/zip" aria-label={`${item.projectName} ZIP 다시 선택`} onChange={(e) => setRetryFiles((old) => ({ ...old, [item.id]: e.target.files?.[0] || null }))} /><button className="refresh-button" disabled={busy} onClick={() => resumeSubmission(item.id)}>업로드·접수 재시도</button></> : null}{item.needsQueueRepair ? <button className="refresh-button" disabled={busy} onClick={() => repairQueue(item.id)}>대기열 복구</button> : null}{item.status !== 'awaiting_upload' ? <button className="refresh-button" onClick={() => refreshSubmission(item.id)}>상태 갱신</button> : null}</div>{item.status === 'failed' ? <p className="failure-note">오프라인 호환 조건을 확인한 뒤 새 ZIP으로 다시 신청해 주세요.</p> : null}</article>)}</div>}
      </section> : null}

      <footer className="footer"><span>WEB2PSP · OFFLINE PSP PORTING</span><span>지원 결과는 PSP 실기기 호환성을 보증하지 않습니다.</span></footer>
    </main>
  );
}
