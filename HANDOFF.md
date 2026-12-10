# Web2PSP 작업 인수인계

## 저장소 기준

공개 저장소는 `https://github.com/Megiddo-Cmd/Web2PSP`다. 현재 작업 복사본은 `/home/ubuntu/web2pspconv/upstream-Web2PSP`의 `main` 브랜치다. PSP 런타임과 오프라인 보안 관련 기존 작업은 아래 이전 작업 기록을 유지한다.

이전 온라인/TLS 작업 당시 작업 복사본은 `/tmp/Web2PSP-public`이었고 기준 커밋은 `21b66bb`였다. 그 기록은 해당 시점의 기준 정보다. 씬별 입력 매핑, 480×272 화면, `--offline`의 서버/WebSocket/CDN 사전 차단, 빌드 산출물 제외 규칙은 계속 유지한다.

## 2026-12-10: 웹 ZIP 빌드 포털과 네이티브 iPhone 앱

### 웹 포털 동작

웹 포털은 GitHub 로그인 없이 ZIP을 업로드하고 PSP 빌드를 제출한다. 빌드 상태를 자동 갱신하며 완료되면 `EBOOT.PBP` 다운로드 링크를 제공한다. 링크는 `/api/submissions/[id]/download`에 연결된다. 다운로드 요청 때 작업 소유권을 검사하고, private Blob의 새 단기 URL로 리다이렉트한다.

익명 세션은 서버 서명 쿠키를 사용하고 7일 뒤 만료된다. 세션 서명과 IP HMAC에는 `GITHUB_OAUTH_CLIENT_SECRET`을 사용한다. 익명 요청은 검증된 IP가 있어야 한다. 일일 제한은 IP HMAC별 3건이며 원문 IP는 기록하지 않는다. 로그인된 GitHub 계정은 계정별 일일 3건 제한을 유지한다. 대기열 동시 작업 제한도 유지한다.

기존 사용자 동의 항목은 그대로 표시하고 서버에서도 검사한다. 동의를 자동으로 선택하거나 동의했다고 간주하지 않는다.

제출 ZIP과 EBOOT는 private Vercel Blob에 7일 TTL로 저장한다. 업로드 상한은 50 MB다. Worker는 경로 탈출, 심볼릭 링크, 특수 파일, 중복 경로, 암호화 ZIP을 거부한다. 압축 해제 파일 수와 용량에도 제한이 있다. 빌드는 오프라인 checker와 기존 신뢰된 PSPDEV 기반 Worker를 사용한다.

업로드 완료 후 `GITHUB_ACTIONS_DISPATCH_TOKEN`이 설정되어 있으면 서버가 `workflow_dispatch`를 요청한다. 토큰이 없거나 dispatch가 실패하면 큐에 남고 기본 브랜치의 예약 Worker가 처리한다. Workflow는 10분마다 한 작업을 처리한다. GitHub Actions artifact에는 업로드 ZIP이나 빌드 결과를 저장하지 않는다.

### 네이티브 iPhone 앱

Expo 프로젝트는 `ios-app/`에 있다. 앱은 GitHub Device Flow로 로그인하고 ZIP을 제출한다. 서버는 GitHub access token을 앱에 전달하지 않고, GitHub 사용자 확인 후 서명된 12시간 세션을 발급한다. 앱은 세션을 iOS Keychain에 저장하고 API 호출에 Bearer 토큰으로 사용한다. 결과 파일은 iOS 공유 시트로 저장할 수 있다.

GitHub OAuth App에서 Device Flow를 활성화해야 한다. 로컬 실행은 다음과 같다.

```bash
cd ios-app
npm ci
npx expo start
```

`EXPO_PUBLIC_API_URL`로 포털 주소를 바꿀 수 있다. 기본 주소는 `https://web2psp-porting.vercel.app`이다. 현재 Expo SDK는 `~58.1.2`다. iOS 서명, TestFlight 배포, App Store 제출은 별도 Apple 개발자 계정과 네이티브 빌드 설정이 필요하다. GitHub Actions Worker는 PSP용 EBOOT를 만들며 iOS 앱 패키지를 빌드하지 않는다.

### 배포 환경 변수

- `GITHUB_OAUTH_CLIENT_SECRET`: 필수다. 익명 웹 세션, iPhone 세션, IP HMAC 서명에 사용한다. 코드에서 최소 길이는 20자다. Vercel의 Sensitive 환경 변수로 설정한다.
- `GITHUB_OAUTH_CLIENT_ID`: iPhone 앱의 Device Flow 로그인에 사용한다. 웹의 익명 업로드에는 GitHub 로그인이 필요하지 않다.
- `GITHUB_ACTIONS_DISPATCH_TOKEN`: 선택 사항이다. 빌드 접수 직후 Actions를 시작하려면 필요하다. `Megiddo-Cmd/Web2PSP`만 허용하는 fine-grained token을 쓰고 Actions 권한만 부여한다.
- `BLOB_READ_WRITE_TOKEN`: private Vercel Blob 연결 시 Vercel이 제공한다.

Client secret과 PAT를 저장소에 커밋하지 않는다. Vercel Hobby는 비상업적 용도로만 사용한다. 포털은 민감하거나 비밀인 프로젝트 ZIP을 받지 않는다.

## 검증 및 남은 확인

이번 변경에서 Next.js 프로덕션 빌드와 익명 세션/IP HMAC 단위 테스트가 통과했다. 로컬 HTTP 점검에서 동일 출처의 익명 세션 생성과 쿠키 재사용이 성공했고, 외부 Origin 요청은 403으로 거부됐다. `ios-app`의 `npm run typecheck`와 `git diff --check`도 통과했다.

실제 Vercel 환경에서 GitHub Actions dispatch와 PSPDEV Worker의 EBOOT 생성·다운로드까지 이어지는 종단 간 검증은 하지 않았다. Vercel의 배포 상태와 Production/Preview 환경 변수 설정을 별도로 확인한다. `GITHUB_ACTIONS_DISPATCH_TOKEN`을 추가하거나 바꾸면 Vercel을 재배포해야 한다.

웹 로컬 검증은 다음 명령으로 실행한다.

```bash
cd website
npm ci
npm run build
```

iPhone 앱의 TypeScript 확인은 다음과 같다.

```bash
cd ios-app
npm ci
npm run typecheck
```

## 이전 작업: PSP 온라인 모드와 TLS 보안

`install-SDK-Ubuntu.sh`는 Ubuntu x86_64에서 PSPDEV 공식 x86_64 릴리스를 사용하고, aarch64에서는 공식 `pspdev` 전체 소스 빌드 경로를 선택한다. `--prefix`, `--source`, `--prebuilt`, `--dry-run`을 지원한다. 기본 경로는 `$HOME/pspdev`다. 기존 비어 있지 않은 SDK 폴더는 덮어쓰지 않는다. 스크립트는 명시적으로 호출할 때만 apt와 사용자 Bash 설정을 변경한다. Web2PSP 빌드에서 자동 실행되지 않는다.

`Web2PSP.sh`는 `--online`과 `--offline`의 동시 사용을 거부한다. 현재 `--online`은 기능이 아니라 명시적 차단이다. 보안 실패-닫힘 검사는 PSP 툴체인 확인과 output 생성 전에 실행된다.

PSP user-mode에서 강한 CSPRNG를 제공하는 경로가 검증되지 않았다. PSPSDK `psputils.h`의 MT19937은 일반 PRNG다. PSP KIRK command 0xE 문서는 PRNG의 내부 동작이 deterministic이며 함수가 알려지지 않았다고 기록한다. `sceUtilsBufferCopyWithRange`의 PSPSDK user-mode import와 entropy 보안 성질도 확인되지 않았다. 시간값, MT19937, KIRK 호출을 CSPRNG처럼 사용하거나 TLS 핸드셰이크를 구현하지 않는다.

Mbed TLS는 PSP TCP read/write를 `mbedtls_ssl_set_bio()` 콜백으로 연결할 수 있고 bare-metal 포팅을 지원한다. 기존 조사 당시 LTS 후보는 4.1.2였고 최신 릴리스는 4.3.0이었다. 통합 직전에 최신 보안 권고와 PSP GCC 호환성을 다시 확인한다. TLS 라이브러리, PSP Wi-Fi/TCP, 인증서 검증, HTTPS JavaScript API는 아직 추가되지 않았다.

온라인 기능을 다시 검토하려면 검증된 entropy 공급자와 초기화 실패 시 fail-closed 동작을 먼저 확인한다. 이후 TLS 포팅, TCP/Wi-Fi, 인증서 체인과 호스트 이름 검증, 신뢰 시계 정책, 연결 및 응답 크기 제한, timeout, JavaScript API 계약을 설계한다. 안전한 entropy 공급자가 없으면 HTTPS 모드를 구현 가능하다고 약속하지 않는다.

`projects/README.md`는 게임 폴더 배치와 `server/`가 외부 호스트용이며 EBOOT 안에서는 inert data임을 설명한다. `README.md`는 온라인 차단과 SDK installer 경로를 설명한다. `tests/test_cli_guards.sh`는 online fail-closed 동작, output 비생성, installer dry-run, aarch64에서 x86_64 prebuilt 차단을 확인한다.

이전 검증에서는 `tests/run_host_tests.sh`의 C 런타임/렌더러 회귀 테스트, Python 19개 테스트, CLI 가드, installer dry-run, `bash -n`, Python bytecode compile, `git diff --check`가 통과했다. 당시 Ubuntu 24.04 aarch64 환경에서는 installer dry-run만 수행했다. PSPDEV/PSPSDK가 없는 환경에서 타깃 빌드를 했다고 주장하지 않는다.

## 조사 근거

- [PSPDEV Ubuntu 설치 안내](https://pspdev.github.io/installation/ubuntu.html)와 [공식 PSPDEV 저장소](https://github.com/pspdev/pspdev)
- [PSP KIRK 문서](https://www.psdevwiki.com/psp/Kirk)와 [PSPSDK `psputils.h`](https://github.com/pspdev/pspsdk/blob/master/src/user/psputils.h)
- [Mbed TLS 4.1.2 릴리스](https://github.com/Mbed-TLS/mbedtls/releases/tag/mbedtls-4.1.2), [릴리스 목록](https://github.com/Mbed-TLS/mbedtls/releases), [포팅 가이드](https://mbed-tls.readthedocs.io/en/latest/kb/how-to/how-do-i-port-mbed-tls-to-a-new-environment-OS/)
