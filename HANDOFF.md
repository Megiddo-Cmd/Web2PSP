# Web2PSP 작업 인수인계

## 저장소 기준

공개 저장소는 `https://github.com/Megiddo-Cmd/Web2PSP`이고, 작업 복사본은 `/tmp/Web2PSP-public`의 `main` 브랜치다. 이 작업 시작 시 `origin/main`과 로컬 HEAD는 `21b66bb`로 일치했고 작업 트리는 깨끗했다. 기존 씬별 입력 매핑, 고정 480×272 화면, 공개 저장소 정리, `--offline` 서버/WebSocket/CDN 사전 차단, 빌드 산출물 제외 규칙을 유지한다.

## 이번 이어받은 작업

- `install-SDK-Ubuntu.sh` 추가. Ubuntu x86_64에서는 PSPDEV 공식 x86_64 릴리스를 사용하고, aarch64에서는 공식 `pspdev` 전체 소스 빌드 경로를 선택한다. `--prefix`, `--source`, `--prebuilt`, `--dry-run`을 지원한다. 기본 경로는 `$HOME/pspdev`; 기존 비어 있지 않은 SDK 폴더를 덮어쓰지 않는다. 설치 스크립트는 호출 시에만 apt와 사용자 Bash 설정을 변경하며 Web2PSP 빌드에서 자동 실행되지 않는다. 현재 샌드박스 Ubuntu 24.04/aarch64에서 `--dry-run`만 확인했으며 SDK를 설치하지 않았다.
- `Web2PSP.sh`는 `--online` 플래그를 파싱하고 `--offline`과 상호 배타 처리한다. 온라인 빌드는 `projects/<name>` 아래의 기존 디렉터리만 받으며, 보안 실패-닫힘 가드가 PSP 툴체인 확인이나 output 생성 전에 중단시킨다. 지금 `--online`은 기능이 아니라 명시적 차단이다.
- 차단 이유는 PSP user-mode homebrew용 강한 CSPRNG 경로를 검증하지 못했기 때문이다. PSPSDK `psputils.h`의 MT19937 API는 일반 PRNG이므로 TLS 용도로 사용할 수 없다. PSP KIRK 문서는 command 0xE를 PRNG라고 부르지만, 내부 PRNG가 deterministic이고 함수가 알려지지 않았다고 기록한다. 또한 `sceUtilsBufferCopyWithRange`의 PSPSDK 지원 user-mode import와 엔트로피 보안 성질이 확인되지 않았다. 시간값/MT19937/KIRK 호출을 CSPRNG로 가장하거나 TLS 핸드셰이크를 구현하는 것은 안전하지 않다.
- `projects/README.md`에 게임 폴더 배치와 `server/`는 외부 호스트용이며 EBOOT 안에 들어가더라도 inert data라는 점을 기록했다. `README.md`도 온라인 차단과 installer 경로를 설명한다.
- `tests/test_cli_guards.sh`를 추가하고 `tests/run_host_tests.sh`에서 실행하도록 연결했다. `--offline`+`--online` 거부, online fail-closed 메시지, output 생성 방지, installer dry-run 및 aarch64에서 x86_64 prebuilt 차단을 검사한다.

## TLS 선택 및 미해결 조건

Mbed TLS는 PSP TCP read/write를 `mbedtls_ssl_set_bio()` 콜백으로 연결할 수 있고 bare-metal/새 환경 포팅을 지원한다. 버전 선택 후보는 TLS 1.2/1.3 구현이 있는 Mbed TLS 4.1 LTS 라인의 최신 패치 버전(조사 당시 4.1.2)이다. 해당 릴리스는 보안 수정이 포함되어 있고 4.1 LTS 지원은 최소 2029년 3월까지로 표기된다. 같은 조사 시점에 4.3.0이 전체 최신 릴리스였으므로, 실제 통합 직전 최신 보안 권고 및 PSP GCC 호환성을 재확인하고 LTS 4.1.2와 기능 브랜치 중 선택해야 한다. TLS 라이브러리, PSP Wi-Fi/TCP, 인증서 검증, JS HTTPS API는 아직 코드에 추가하지 않았다.

최소한 보안성이 검증된 강한 entropy 공급 경로가 확인되고, PSP user-mode 호출과 하드웨어/펌웨어 별 동작이 검토되기 전까지 `--online` 차단을 제거하지 않는다. 서버 인증서 체인 및 호스트 이름 검증, 검증에 필요한 신뢰 시계/정책, 연결 및 응답 크기 제한, timeout, HTTPS API 계약도 통합 설계에 포함해야 한다. Mbed TLS 포팅 가이드는 entropy source 강도 평가 책임을 포팅 담당자에게 둔다.

## 검증 및 다음 단계

검증 완료: `tests/run_host_tests.sh`가 C 런타임/렌더러 회귀 테스트와 Python 19개 테스트 모두 통과했고, 새 CLI online fail-closed/상호 배타성, output 비생성, installer help/dry-run/aarch64 prebuilt 거부 테스트도 통과했다. 셸 스크립트별 `bash -n`, Python bytecode compile, `git diff --check`도 통과했다. Ubuntu 24.04 aarch64 환경에서 installer dry-run이 공식 source route를 선택했으며 실제 apt 설치나 SDK 빌드는 하지 않았다. PSPDEV/PSPSDK가 없는 이 샌드박스에서 타깃 빌드를 했다고 주장하지 않는다. 사용자가 PSP 타깃 빌드를 직접 수행할 예정이다.

온라인 기능을 계속하기 위한 선결 조건은 (1) 공식/검증된 PSP user-mode CSPRNG 엔트로피 공급 API와 호출 조건을 확인하거나 외부 하드웨어 RNG를 사용하기로 하는 것, (2) entropy 초기화 오류 때 fail closed 보장, (3) 이후 Mbed TLS 고정 릴리스 포팅/검증, TCP/Wi-Fi 연결 구현, 인증서 검증, JS API 및 timeout/메모리 제한 정의다. 안전한 entropy 공급자를 확보하지 못하면 HTTPS 온라인 모드는 구현 가능하다고 약속하지 않는다.

## 조사 근거

- [PSPDEV Ubuntu 설치 안내](https://pspdev.github.io/installation/ubuntu.html)는 Ubuntu 의존성과 x86_64 prebuilt를 안내한다. [공식 PSPDEV 전체 저장소](https://github.com/pspdev/pspdev)는 전체 SDK 환경 설치용이며 source `build-all.sh` 절차를 제공한다.
- [PSP KIRK 문서](https://www.psdevwiki.com/psp/Kirk)는 command 0xE PRNG와 알려지지 않은 deterministic 내부 PRNG를 기술한다. [PSPSDK `psputils.h`](https://github.com/pspdev/pspsdk/blob/master/src/user/psputils.h)는 MT19937 API를 의사난수로 문서화한다.
- [Mbed TLS 4.1.2 릴리스](https://github.com/Mbed-TLS/mbedtls/releases/tag/mbedtls-4.1.2), [릴리스 목록](https://github.com/Mbed-TLS/mbedtls/releases), [포팅 가이드](https://mbed-tls.readthedocs.io/en/latest/kb/how-to/how-do-i-port-mbed-tls-to-a-new-environment-OS/)를 참조한다. 포팅 가이드는 자체 entropy source를 등록할 수 있지만 강도 평가가 통합자 책임이라고 명시한다.
