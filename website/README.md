# Web2PSP ZIP 빌드 포털

Vercel Hobby에서 비상업적 Web2PSP 빌드를 제공합니다. 웹에서는 GitHub 로그인 없이 임시 익명 세션으로 ZIP을 올리고, 빌드 완료 후 EBOOT.PBP 다운로드 링크를 받습니다. ZIP은 private Vercel Blob에 저장되고, GitHub Actions runner가 OIDC로 단기 Blob URL을 받아 PSPDEV 기반 네트워크 차단 컨테이너에서 `--offline` 빌드를 실행합니다. ZIP이나 결과물은 GitHub Actions artifact에 저장하지 않습니다.

## 필수 Vercel 환경 변수

- `GITHUB_OAUTH_CLIENT_ID`
- `GITHUB_OAUTH_CLIENT_SECRET` (Vercel의 Sensitive 환경 변수로 Production, Preview, Development에 설정)
- `GITHUB_ACTIONS_DISPATCH_TOKEN` (선택 사항. 빌드 접수 직후 워크플로를 시작하려면 설정)
- Vercel private Blob 연결 시 자동으로 설정되는 `BLOB_READ_WRITE_TOKEN`

웹 업로드에는 GitHub 로그인이 필요하지 않습니다. `GITHUB_OAUTH_CLIENT_SECRET`은 웹 익명 세션과 iPhone 세션 서명에 사용되고, `GITHUB_OAUTH_CLIENT_ID`는 네이티브 앱의 Device Flow 로그인에 사용됩니다. iPhone 로그인을 쓰려면 GitHub OAuth App에서 **Enable Device Flow**를 켭니다. Client secret은 저장소에 커밋하지 말고 Vercel의 Sensitive 환경 변수로 등록합니다.

`GITHUB_ACTIONS_DISPATCH_TOKEN`에는 `Megiddo-Cmd/Web2PSP` 저장소만 허용하는 fine-grained personal access token을 사용하고, Repository permissions에서 `Actions: Read and write`만 부여합니다. 토큰은 Vercel의 Sensitive 환경 변수로 저장합니다. 이 값이 없거나 GitHub가 즉시 실행 요청을 거절하면 작업은 큐에 남고 주기 실행 워커가 처리합니다.

## 네이티브 iPhone 앱

앱 소스는 [`ios-app/`](../ios-app/)에 있습니다. 이 앱은 GitHub Device Flow로 로그인하고, ZIP을 선택해 빌드를 직접 시작합니다. 업로드가 끝나면 기존 비공개 큐에 들어가며, 완료된 `EBOOT.PBP`는 iOS 공유 시트를 통해 파일 앱 등에 저장할 수 있습니다. 세션은 iPhone Keychain에 저장되고 12시간 뒤 만료됩니다.

OAuth Device Flow API는 GitHub access token을 앱에 전달하지 않습니다. 서버가 GitHub 사용자 정보를 확인한 뒤 기존 서명 방식의 짧은 세션 토큰을 발급합니다. 네이티브 요청은 이 토큰을 `Authorization: Bearer` 헤더에 담습니다.

로컬 개발은 다음과 같이 실행합니다.

```bash
cd ios-app
npm ci
npx expo start
```

`EXPO_PUBLIC_API_URL`을 지정하면 테스트 포털 URL을 사용할 수 있습니다. 기본값은 `https://web2psp-porting.vercel.app`입니다. iOS 네이티브 서명 및 TestFlight 배포는 Apple 개발자 계정과 별도 iOS 빌드 절차가 필요합니다. GitHub Actions는 PSP용 EBOOT를 빌드하며 iOS 앱 패키지를 만들지는 않습니다.

## 동작/제한

- 웹 업로드는 로그인 없이 사용할 수 있습니다. 익명 세션 쿠키는 7일간 유효하며, 익명 빌드는 공인 IP 기준 하루 최대 3건으로 제한합니다. 같은 네트워크를 사용하는 이용자는 한도를 공유합니다. 제한 키는 HMAC 해시로 저장하고 원본 IP는 빌드 기록에 쓰지 않습니다.
- 업로드 상한 50 MB. ZIP은 worker 안에서 최대 5,000개 파일, 최대 256 MiB 압축 해제 용량, 파일당 64 MiB로 검사합니다. 경로 탈출, 심볼릭 링크, 특수 파일, 중복 경로, 암호화 ZIP은 거부합니다.
- 신청 ZIP은 프로젝트 루트에 `index.html`이 있거나 단일 최상위 디렉터리 안에 `index.html`이 있어야 합니다.
- `server/`, WebSocket, 원격/CDN 스크립트는 offline checker에서 거부됩니다. 업로드된 `package.json` scripts는 실행하지 않고 `npm install`도 하지 않습니다. 기존 로컬 `node_modules`는 EBOOT에 포함되지 않으며, trusted/pinned 빌드 도구만 사용합니다.
- ZIP 업로드 완료 후 `GITHUB_ACTIONS_DISPATCH_TOKEN`이 있으면 GitHub Actions `workflow_dispatch`로 즉시 실행을 요청합니다. 요청이 실패하거나 토큰이 없으면 10분 간격 schedule worker가 큐를 처리합니다. worker workflow는 기본 브랜치에서 실행됩니다.
- ZIP은 업로드 후 7일 TTL, 결과물은 생성 후 7일 TTL로 private Blob에 저장합니다. Vercel의 TTL 정리는 매일 적용되어 실제 삭제는 7일보다 늦을 수 있습니다.
- Vercel Hobby는 비상업적 사용에만 사용합니다. Hobby 약관에서 제출 콘텐츠를 AI/ML 학습 및 서비스 개선에 사용할 수 있다고 고지하므로 민감/비밀 자료를 받지 않습니다.

## 로컬 검증

```bash
npm ci
npm run build
```

Worker 컨테이너는 `.github/workflows/offline-psp-worker.yml`에서 PSPDEV 공식 컨테이너 digest를 고정해 생성합니다. 실제 PSP/PBP 출력 검증은 PSPDEV container runtime에서 수행해야 합니다.
