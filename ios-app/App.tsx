import { StatusBar } from 'expo-status-bar';
import * as DocumentPicker from 'expo-document-picker';
import * as FileSystem from 'expo-file-system/legacy';
import * as SecureStore from 'expo-secure-store';
import * as Sharing from 'expo-sharing';
import { useEffect, useRef, useState } from 'react';
import {
  ActivityIndicator, AppState, Linking, Pressable, SafeAreaView, ScrollView,
  StyleSheet, Text, TextInput, View,
} from 'react-native';

const API_BASE = (process.env.EXPO_PUBLIC_API_URL || 'https://web2psp-porting.vercel.app').replace(/\/$/, '');
const SESSION_KEY = 'web2psp.session.v1';
const CONSENT_VERSION = '2026-12-05-v1';
const CONSENT_KEYS = ['nonCommercial', 'nonSensitive', 'providerTerms', 'rights'] as const;
type ConsentKey = (typeof CONSENT_KEYS)[number];
type DeviceFlow = { device_code: string; user_code: string; verification_uri: string; expires_in: number; interval: number };
type Submission = { id: string; projectName: string; status: string; downloadUrl?: string | null };

async function requestJson<T>(path: string, options: { method?: string; token?: string | null; body?: unknown } = {}): Promise<T> {
  const response = await fetch(`${API_BASE}${path}`, {
    method: options.method || 'GET',
    headers: {
      Accept: 'application/json',
      ...(options.body === undefined ? {} : { 'Content-Type': 'application/json' }),
      ...(options.token ? { Authorization: `Bearer ${options.token}` } : {}),
    },
    ...(options.body === undefined ? {} : { body: JSON.stringify(options.body) }),
  });
  const payload = await response.json().catch(() => ({}));
  if (!response.ok) throw new Error(payload.error || `요청에 실패했습니다 (${response.status}).`);
  return payload as T;
}

function statusLabel(status: string) {
  if (status === 'awaiting_upload') return '업로드 확인 중';
  if (status === 'queued') return '빌드 대기 중';
  if (status === 'building') return 'PSP 빌드 중';
  if (status === 'completed') return '빌드 완료';
  if (status === 'failed') return '빌드 실패';
  return status;
}

export default function App() {
  const [token, setToken] = useState<string | null>(null);
  const [login, setLogin] = useState('');
  const [flow, setFlow] = useState<DeviceFlow | null>(null);
  const [file, setFile] = useState<DocumentPicker.DocumentPickerAsset | null>(null);
  const [description, setDescription] = useState('PSP에서 실행할 웹 프로젝트입니다.');
  const [consents, setConsents] = useState<Record<ConsentKey, boolean>>({ nonCommercial: false, nonSensitive: false, providerTerms: false, rights: false });
  const [submission, setSubmission] = useState<Submission | null>(null);
  const [busy, setBusy] = useState(false);
  const [error, setError] = useState('');
  const [notice, setNotice] = useState('');
  const pollActive = useRef(false);

  useEffect(() => {
    SecureStore.getItemAsync(SESSION_KEY).then((saved) => { if (saved) setToken(saved); })
      .catch(() => setError('기기의 보안 저장소를 사용할 수 없습니다.'));
  }, []);

  useEffect(() => {
    if (!token) return;
    let cancelled = false;
    requestJson<{ submissions: Submission[] }>('/api/submissions', { token }).then((result) => {
      if (!cancelled && result.submissions.length) setSubmission(result.submissions[0]);
    }).catch((cause) => { if (!cancelled && cause instanceof Error) setError(cause.message); });
    return () => { cancelled = true; };
  }, [token]);

  useEffect(() => {
    if (!token || !submission || ['completed', 'failed'].includes(submission.status)) return;
    let cancelled = false;
    const poll = async () => {
      try {
        const result = await requestJson<{ submission: Submission }>(`/api/submissions/${encodeURIComponent(submission.id)}`, { token });
        if (!cancelled) setSubmission(result.submission);
      } catch (cause) { if (!cancelled && cause instanceof Error) setError(cause.message); }
    };
    const timer = setInterval(() => { if (AppState.currentState === 'active') void poll(); }, 10000);
    void poll();
    return () => { cancelled = true; clearInterval(timer); };
  }, [token, submission?.id, submission?.status]);

  const beginLogin = async () => {
    setBusy(true); setError(''); setNotice('GitHub 기기 인증을 시작합니다.');
    try {
      const started = await requestJson<DeviceFlow>('/api/auth/device-flow/start', { method: 'POST', body: {} });
      setFlow(started);
      setNotice('인증 페이지에서 코드를 입력하세요. 앱으로 돌아오면 승인을 확인합니다.');
    } catch (cause) { setError(cause instanceof Error ? cause.message : 'GitHub 로그인을 시작하지 못했습니다.'); }
    finally { setBusy(false); }
  };

  const visitVerificationPage = async () => {
    if (!flow) return;
    try { await Linking.openURL(flow.verification_uri); }
    catch { setError('GitHub 인증 페이지를 열지 못했습니다. URL을 브라우저에서 직접 열어 주세요.'); }
  };

  const openApproval = async () => {
    if (!flow) return;
    try {
      if (pollActive.current) return;
      pollActive.current = true;
      const expiresAt = Date.now() + flow.expires_in * 1000;
      let interval = Math.max(5, flow.interval) * 1000;
      while (Date.now() < expiresAt && pollActive.current) {
        await new Promise((resolve) => setTimeout(resolve, interval));
        if (!pollActive.current) break;
        const result = await requestJson<{ status: string; interval?: number; sessionToken?: string; user?: { login: string } }>('/api/auth/device-flow/poll', {
          method: 'POST', body: { device_code: flow.device_code },
        });
        if (result.status === 'authorized' && result.sessionToken) {
          await SecureStore.setItemAsync(SESSION_KEY, result.sessionToken, { keychainAccessible: SecureStore.AFTER_FIRST_UNLOCK });
          setToken(result.sessionToken); setLogin(result.user?.login || 'GitHub 사용자'); setFlow(null); setNotice('GitHub 계정에 연결했습니다.');
          return;
        }
        if (result.interval) interval = Math.max(interval / 1000, result.interval) * 1000;
      }
      if (pollActive.current) setError('기기 인증이 만료됐습니다. 다시 로그인해 주세요.');
    } catch (cause) { setError(cause instanceof Error ? cause.message : 'GitHub 승인을 확인하지 못했습니다.'); }
    finally { pollActive.current = false; }
  };

  const signOut = async () => {
    pollActive.current = false; await SecureStore.deleteItemAsync(SESSION_KEY);
    setToken(null); setLogin(''); setSubmission(null); setNotice('로그아웃했습니다.'); setError('');
  };

  const chooseZip = async () => {
    setError('');
    try {
      const result = await DocumentPicker.getDocumentAsync({ type: ['application/zip', 'application/x-zip-compressed'], copyToCacheDirectory: true, multiple: false });
      if (result.canceled) return;
      const picked = result.assets[0];
      if (!picked.name.toLowerCase().endsWith('.zip')) throw new Error('ZIP 파일만 선택할 수 있습니다.');
      if (picked.size != null && picked.size > 50 * 1024 * 1024) throw new Error('ZIP은 50 MB 이하여야 합니다.');
      setFile(picked);
    } catch (cause) { setError(cause instanceof Error ? cause.message : '파일을 선택하지 못했습니다.'); }
  };

  const startBuild = async () => {
    if (!token || !file) return;
    if (!CONSENT_KEYS.every((key) => consents[key])) { setError('네 가지 동의 항목을 모두 확인해 주세요.'); return; }
    if (description.trim().length < 10) { setError('프로젝트 설명은 10자 이상 입력해 주세요.'); return; }
    setBusy(true); setError(''); setNotice('빌드 작업을 접수하고 ZIP을 안전하게 업로드합니다.');
    try {
      const projectName = file.name.replace(/\.zip$/i, '').trim().slice(0, 80);
      const created = await requestJson<{ id: string }>('/api/submissions', {
        method: 'POST', token,
        body: { projectName: projectName.length >= 2 ? projectName : 'PSP 프로젝트', description: description.trim(), projectUrl: '', consentVersion: CONSENT_VERSION, consents: { nonCommercial: true, nonSensitive: true, providerTerms: true, rights: true } },
      });
      const upload = await requestJson<{ uploadUrl: string }>(`/api/submissions/${encodeURIComponent(created.id)}/upload`, { method: 'POST', token });
      const uploaded = await FileSystem.uploadAsync(upload.uploadUrl, file.uri, {
        httpMethod: 'PUT', uploadType: FileSystem.FileSystemUploadType.BINARY_CONTENT,
        headers: { 'Content-Type': 'application/zip' },
      });
      if (uploaded.status < 200 || uploaded.status >= 300) throw new Error(`ZIP 업로드에 실패했습니다 (${uploaded.status}).`);
      const finished = await requestJson<{ ok: boolean; status: string }>(`/api/submissions/${encodeURIComponent(created.id)}/finish`, { method: 'POST', token, body: {} });
      setSubmission({ id: created.id, projectName, status: finished.status || 'queued' });
      setNotice('빌드 대기열에 추가했습니다. 완료되면 이 화면에서 EBOOT.PBP를 받을 수 있습니다.'); setFile(null);
    } catch (cause) { setError(cause instanceof Error ? cause.message : '빌드 작업을 접수하지 못했습니다.'); }
    finally { setBusy(false); }
  };

  const downloadResult = async () => {
    if (!token || !submission) return;
    setBusy(true); setError('');
    try {
      const result = await requestJson<{ submission: Submission }>(`/api/submissions/${encodeURIComponent(submission.id)}`, { token });
      const url = result.submission.downloadUrl;
      if (!url) throw new Error('아직 EBOOT.PBP를 받을 수 없습니다.');
      const target = `${FileSystem.documentDirectory || FileSystem.cacheDirectory}EBOOT-${submission.id}.PBP`;
      const saved = await FileSystem.downloadAsync(url, target);
      if (saved.status < 200 || saved.status >= 300) throw new Error(`다운로드에 실패했습니다 (${saved.status}).`);
      if (await Sharing.isAvailableAsync()) await Sharing.shareAsync(saved.uri, { mimeType: 'application/octet-stream', UTI: 'com.apple.generic' });
      else setNotice(`파일을 앱 문서에 저장했습니다: ${saved.uri}`);
    } catch (cause) { setError(cause instanceof Error ? cause.message : 'EBOOT.PBP를 내려받지 못했습니다.'); }
    finally { setBusy(false); }
  };

  const toggleConsent = (key: ConsentKey) => setConsents((current) => ({ ...current, [key]: !current[key] }));

  return (
    <SafeAreaView style={styles.safe}>
      <StatusBar style="light" />
      <ScrollView contentContainerStyle={styles.page} keyboardShouldPersistTaps="handled">
        <View style={styles.hero}>
          <Text style={styles.brand}>WEB2PSP</Text>
          <Text style={styles.title}>iPhone에서 EBOOT.PBP 빌드</Text>
          <Text style={styles.subtitle}>ZIP을 올리면 격리된 GitHub Actions 러너가 PSP 앱을 빌드합니다.</Text>
        </View>
        {!token ? (
          <View style={styles.card}>
            <Text style={styles.sectionTitle}>GitHub 계정 연결</Text>
            <Text style={styles.body}>기기 인증을 마치면 이 iPhone의 보안 저장소에 세션을 저장합니다. GitHub 비밀번호는 앱에 입력하지 않습니다.</Text>
            {flow ? <>
              <Text style={styles.codeLabel}>GitHub에 입력할 코드</Text><Text selectable style={styles.code}>{flow.user_code}</Text>
              <Pressable style={styles.secondaryButton} onPress={() => void visitVerificationPage()}><Text style={styles.secondaryText}>인증 페이지 열기</Text></Pressable>
              <Pressable style={styles.button} disabled={busy} onPress={() => void openApproval()}><Text style={styles.buttonText}>GitHub 승인 확인</Text></Pressable>
            </> : <Pressable style={styles.button} disabled={busy} onPress={() => void beginLogin()}>
              {busy ? <ActivityIndicator color="#ffffff" /> : <Text style={styles.buttonText}>GitHub로 로그인</Text>}
            </Pressable>}
          </View>
        ) : <>
          <View style={styles.accountRow}><Text style={styles.account}>GitHub: {login || '연결됨'}</Text><Pressable onPress={() => void signOut()}><Text style={styles.signOut}>로그아웃</Text></Pressable></View>
          <View style={styles.card}>
            <Text style={styles.sectionTitle}>새 PSP 빌드</Text>
            <Text style={styles.body}>프로젝트 폴더를 ZIP으로 압축하고 루트에 index.html을 포함하세요. 최대 50 MB.</Text>
            <Pressable style={styles.secondaryButton} onPress={() => void chooseZip()}><Text style={styles.secondaryText}>{file ? `선택됨: ${file.name}` : 'ZIP 파일 선택'}</Text></Pressable>
            <Text style={styles.fieldLabel}>프로젝트 설명</Text>
            <TextInput value={description} onChangeText={setDescription} multiline maxLength={1200} style={styles.input} placeholder="포팅할 프로젝트와 실행 방법을 설명해 주세요." placeholderTextColor="#7c8796" />
            <Text style={styles.fieldLabel}>빌드 및 이용 조건 동의</Text>
            <ConsentRow checked={consents.nonCommercial} onPress={() => toggleConsent('nonCommercial')} text="비상업적 사용이며 업로드한 파일을 빌드하는 데 동의합니다." />
            <ConsentRow checked={consents.nonSensitive} onPress={() => toggleConsent('nonSensitive')} text="민감 정보나 비공개 비밀 자료를 업로드하지 않았습니다." />
            <ConsentRow checked={consents.providerTerms} onPress={() => toggleConsent('providerTerms')} text="Vercel·GitHub Actions 처리와 7일 보관 조건을 확인했습니다." />
            <ConsentRow checked={consents.rights} onPress={() => toggleConsent('rights')} text="파일을 업로드하고 변환할 권리를 보유하고 있습니다." />
            <Pressable style={[styles.button, (busy || !file || !CONSENT_KEYS.every((key) => consents[key])) && styles.disabled]} disabled={busy || !file || !CONSENT_KEYS.every((key) => consents[key])} onPress={() => void startBuild()}>
              {busy ? <ActivityIndicator color="#ffffff" /> : <Text style={styles.buttonText}>빌드 시작</Text>}
            </Pressable>
          </View>
          {submission && <View style={styles.card}>
            <Text style={styles.sectionTitle}>빌드 상태</Text><Text style={styles.project}>{submission.projectName}</Text>
            <Text style={styles.status}>{statusLabel(submission.status)}</Text><Text selectable style={styles.mono}>작업 ID: {submission.id}</Text>
            {submission.status === 'completed' && <Pressable style={styles.button} disabled={busy} onPress={() => void downloadResult()}><Text style={styles.buttonText}>EBOOT.PBP 다운로드 / 공유</Text></Pressable>}
            {submission.status === 'failed' && <Text style={styles.body}>빌드가 실패했습니다. 같은 ZIP으로 새 빌드를 접수할 수 있습니다.</Text>}
          </View>}
        </>}
        {!!notice && <Text style={styles.notice}>{notice}</Text>}
        {!!error && <Text accessibilityRole="alert" style={styles.error}>{error}</Text>}
        <Text style={styles.footer}>서버에서 빌드됩니다. iPhone은 업로드와 결과 파일 저장에 사용됩니다.</Text>
      </ScrollView>
    </SafeAreaView>
  );
}

function ConsentRow({ checked, onPress, text }: { checked: boolean; onPress: () => void; text: string }) {
  return <Pressable accessibilityRole="checkbox" accessibilityState={{ checked }} style={styles.consent} onPress={onPress}>
    <View style={[styles.checkbox, checked && styles.checked]}><Text style={styles.checkmark}>{checked ? '✓' : ''}</Text></View>
    <Text style={styles.consentText}>{text}</Text>
  </Pressable>;
}

const styles = StyleSheet.create({
  safe: { flex: 1, backgroundColor: '#0b1220' }, page: { padding: 22, paddingBottom: 44, gap: 16 },
  hero: { paddingTop: 30, paddingBottom: 12 }, brand: { color: '#70e2c0', fontSize: 13, fontWeight: '800', letterSpacing: 3, marginBottom: 12 },
  title: { color: '#f4f7fb', fontSize: 30, lineHeight: 36, fontWeight: '800', maxWidth: 340 },
  subtitle: { color: '#aab7c8', fontSize: 15, lineHeight: 23, marginTop: 10 },
  card: { backgroundColor: '#151f30', borderColor: '#26364c', borderWidth: 1, borderRadius: 20, padding: 18, gap: 13 },
  sectionTitle: { color: '#f3f6fa', fontSize: 19, fontWeight: '700' }, body: { color: '#aeb9c9', fontSize: 14, lineHeight: 21 },
  button: { backgroundColor: '#17b889', borderRadius: 13, minHeight: 50, alignItems: 'center', justifyContent: 'center', paddingHorizontal: 16, marginTop: 4 },
  buttonText: { color: '#06251d', fontWeight: '800', fontSize: 16 }, disabled: { opacity: 0.45 },
  secondaryButton: { borderColor: '#496079', borderWidth: 1, borderRadius: 12, minHeight: 48, alignItems: 'center', justifyContent: 'center', padding: 12 },
  secondaryText: { color: '#dbe8f6', fontWeight: '600', textAlign: 'center' },
  codeLabel: { color: '#8fa1b7', fontSize: 12, textTransform: 'uppercase', letterSpacing: 1.3, marginTop: 10 },
  code: { color: '#82f1cc', fontSize: 34, fontWeight: '800', letterSpacing: 4, textAlign: 'center', padding: 6 },
  accountRow: { flexDirection: 'row', alignItems: 'center', justifyContent: 'space-between', paddingHorizontal: 3 },
  account: { color: '#b6c3d4', fontSize: 13 }, signOut: { color: '#80ddc1', fontSize: 13, fontWeight: '700' },
  fieldLabel: { color: '#c7d2df', fontSize: 13, fontWeight: '700', marginTop: 5 },
  input: { minHeight: 86, borderRadius: 12, borderWidth: 1, borderColor: '#34465d', backgroundColor: '#101928', color: '#f0f4f9', padding: 12, textAlignVertical: 'top', fontSize: 14, lineHeight: 21 },
  consent: { flexDirection: 'row', gap: 11, alignItems: 'flex-start', paddingVertical: 5 },
  checkbox: { width: 22, height: 22, borderWidth: 1, borderColor: '#71869d', borderRadius: 6, alignItems: 'center', justifyContent: 'center', marginTop: 1 },
  checked: { backgroundColor: '#17b889', borderColor: '#17b889' }, checkmark: { color: '#07271e', fontSize: 15, fontWeight: '900' },
  consentText: { color: '#bac6d5', flex: 1, fontSize: 13, lineHeight: 19 },
  project: { color: '#d8e4f1', fontSize: 15, fontWeight: '600' }, status: { color: '#72e4c1', fontWeight: '800', fontSize: 18 },
  mono: { color: '#8192a8', fontSize: 11 }, notice: { color: '#8ee4cb', fontSize: 13, lineHeight: 19 },
  error: { color: '#ff9c9c', fontSize: 13, lineHeight: 19 },
  footer: { color: '#728198', fontSize: 12, lineHeight: 18, textAlign: 'center', paddingHorizontal: 12, paddingTop: 2 },
});
