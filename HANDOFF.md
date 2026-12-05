# Web2PSP 작업 인수인계

## 저장소와 기준

- 공개 저장소: `https://github.com/Megiddo-Cmd/Web2PSP`
- 작업 복사본: `/tmp/Web2PSP-public`, 브랜치 `main`
- 이번 작업의 기준 커밋: `34a6316` (`Extend CPU 3D, storage, and offline project builds`). 후속 변경은 `--offline`에서 `server/`, WebSocket, remote/CDN script 사용을 거부한다. 다음 작업자는 반드시 `git status --short --branch`, `git log -3 --oneline`, `git fetch origin`으로 상태부터 확인한다.
- 기존 씬별 입력 매핑, 공개 저장소 정책, Bunny/input.json.example 제거 및 빌드 산출물 제외 변경은 보존한다. 화면/Canvas는 항상 480×272다.

## 이번 변경 내용

- `src/runtime/graphics3d.c/.h`, `src/runtime/js_runtime.c`: CPU 3D 렌더러에 정점 법선, transform 역스케일/회전 법선 처리, 법선 없는 면의 face normal 생성, unlit/Lambert/toon 셰이더, material base/light color와 ambient/diffuse/light direction 파싱을 추가했다. BMP 텍스처, near/far clipping 및 깊이 버퍼 기존 구현은 유지한다.
- `examples/hello-web/libs/Web2PSP.js`: 작은 Wavefront OBJ (`v/vt/vn/f`, 음수 인덱스, fan triangulation) parser/file loader와 선형 keyframe transform 보간 헬퍼 추가.
- `examples/3d-textured/`: OBJ와 BMP를 읽어 Lambert material로 렌더링하고 keyframe 회전을 시연하도록 갱신했다.
- `src/runtime/js_runtime.c`: 프로젝트별 기존 파일 저장 API를 전역/`window.localStorage`의 `getItem`, `setItem`, `removeItem`, `clear`, `key`, `length`로 연결했다. 로컬 저장은 기존 stable project ID namespace를 사용한다. 원격 저장과는 현재 연결되어 있지 않다.
- `scripts/precompile_project.js`: 사용자 프로젝트 루트에 이미 설치된 `esbuild`, `@babel/core`, `@babel/preset-env`를 사용해 로컬 정적 script dependencies를 bundle하고 modern syntax를 ES5 대상으로 변환한다. `node_modules` 자체는 EBOOT에 복사하지 않는다. Node built-ins, dynamic require, polyfill 없는 Node/browser API는 지원하지 않는다.
- `Web2PSP.sh --offline --build PROJECT`: 다운로드/설치 없이 로컬 도구만 사용하며 `server/`, WebSocket 사용/의존성, remote/CDN script가 있으면 PSP 툴체인 확인보다 먼저 빌드를 거부한다. 오프라인이 아닌 빌드에서 `PROJECT/server/`가 있을 때 대화형 y/n을 묻고, 선택한 파일은 프로젝트 번들 데이터로만 넣는다. PSP에서 Node 서버는 실행되지 않는다.
- `scripts/bundle_project.py --include-server yes|no`: EBOOT 번들에서 root `server/` 포함을 제어한다.

## 원격 Wi-Fi 저장 미결 사항

Wi-Fi remote save 구현은 PSP 네트워크/TLS 라이브러리, endpoint URL, 인증 방식, API 계약이 아직 정해지지 않아 구현하지 않았다. 서버 폴더를 EBOOT에 포함하는 옵션은 서버를 구동하지 않는다. 원격 저장을 이어가려면 사용자가 base URL, 인증(예: token 방식/키 전달), HTTP method/endpoint, JSON 형식 및 TLS 요구사항을 제공해야 한다. 구현할 때 로컬 `localStorage` 저장파일과 원격 저장소를 파일/키 namespace 모두 분리하고, 기본적으로 데이터 자동 병합·덮어쓰기를 하지 않도록 설계한다.

## 검증

- `./tests/run_host_tests.sh`: C renderer/runtime, Duktape 3D+localStorage JS tests, Python packaging/analyzer/save ID/offline-check tests 수행. 마지막 실행 통과, Python 테스트 19개.
- `node --check scripts/precompile_project.js` 성공. 임시 `node_modules` 도구체인으로 local ESM dependency → esbuild bundle → Babel transform → HTML rewrite 및 server 제외 흐름도 통합 확인했다.
- `bash -n Web2PSP.sh scripts/build.sh`, Python bytecode compile, `git diff --check` 성공. 별도 CLI 통합 검사에서 server/WebSocket 프로젝트가 PSP 툴체인 검사 전에 거부되고, 직접 `scripts/build.sh` 실행도 output 생성 전에 거부됨을 확인했다.
- PSPDEV/PSPSDK와 PPSSPP가 없어 PSP target build/EBOOT 실행은 검증하지 못했다. 이를 완료했다고 말하지 않는다.

## 다음 단계

1. PSPDEV/PSPSDK와 PPSSPP가 준비된 환경에서 실제 EBOOT 빌드와 실행을 검증한다.
2. Wi-Fi 원격 저장을 진행하려면 사용자로부터 base URL, 인증 정책, API/데이터 형식과 TLS 요구사항을 받는다.
