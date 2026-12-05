# Web2PSP 포팅 신청 포털

Vercel Hobby의 비상업적 접수 사이트입니다. GitHub OAuth(`read:user` only)로 신청자 소유권을 확인하고, ZIP은 private Vercel Blob에 브라우저에서 직접 전송합니다. GitHub Actions의 public runner가 OIDC로 short-lived Blob URL을 받아 ZIP을 내려받고, PSPDEV 기반 네트워크 차단 Docker 컨테이너에서 Web2PSP의 `--offline` 경로로 빌드합니다. 제출 ZIP이나 EBOOT는 GitHub Actions artifact에 저장하지 않습니다.

## 필수 Vercel 환경 변수

- `GITHUB_OAUTH_CLIENT_ID`
- `GITHUB_OAUTH_CLIENT_SECRET` (Vercel의 Sensitive 환경 변수로 Production, Preview, Development에 설정)
- Vercel private Blob 연결 시 자동으로 설정되는 `BLOB_READ_WRITE_TOKEN`

GitHub OAuth App은 홈페이지 `https://web2psp-porting.vercel.app`과 callback `https://web2psp-porting.vercel.app/api/auth/callback`로 등록하고 `read:user` 범위만 요청합니다. OAuth client secret은 저장소에 커밋하지 말고 Vercel dashboard에서 `GITHUB_OAUTH_CLIENT_ID`와 `GITHUB_OAUTH_CLIENT_SECRET` 환경변수로 직접 등록합니다. 이 값이 설정되기 전에는 로그인 버튼이 비활성화됩니다.

## 동작/제한

- 업로드 상한 50 MB. ZIP은 worker 안에서 최대 5,000개 파일, 최대 256 MiB 압축 해제 용량, 파일당 64 MiB로 검사합니다. 경로 탈출, 심볼릭 링크, 특수 파일, 중복 경로, 암호화 ZIP은 거부합니다.
- 신청 ZIP은 프로젝트 루트에 `index.html`이 있거나 단일 최상위 디렉터리 안에 `index.html`이 있어야 합니다.
- `server/`, WebSocket, 원격/CDN 스크립트는 offline checker에서 거부됩니다. 업로드된 `package.json` scripts는 실행하지 않고 `npm install`도 하지 않습니다. 기존 로컬 `node_modules`는 EBOOT에 포함되지 않으며, trusted/pinned 빌드 도구만 사용합니다.
- 빌드는 GitHub Actions schedule polling으로 주기적으로 시작되므로 즉시 실행이 보장되지 않습니다. worker workflow는 기본 브랜치에서 실행됩니다.
- ZIP은 업로드 후 7일 TTL, 결과물은 생성 후 7일 TTL로 private Blob에 저장합니다. Vercel의 TTL 정리는 매일 적용되어 실제 삭제는 7일보다 늦을 수 있습니다.
- Vercel Hobby는 비상업적 사용에만 사용합니다. Hobby 약관에서 제출 콘텐츠를 AI/ML 학습 및 서비스 개선에 사용할 수 있다고 고지하므로 민감/비밀 자료를 받지 않습니다.

## 로컬 검증

```bash
npm ci
npm run build
```

Worker 컨테이너는 `.github/workflows/offline-psp-worker.yml`에서 PSPDEV 공식 컨테이너 digest를 고정해 생성합니다. 실제 PSP/PBP 출력 검증은 PSPDEV container runtime에서 수행해야 합니다.
