# Web2PSP 작업 인수인계

## 저장소와 기준

- 공개 저장소: `https://github.com/Megiddo-Cmd/Web2PSP`
- 작업 복사본: `/tmp/Web2PSP-public`, 브랜치 `main`
- 마지막으로 확인된 원격 HEAD: `aa943b9` (`Add software 3D rendering and BMP textures`). 이후 조명·셰이더·재질, OBJ/keyframe 헬퍼, 번들 빌드, JavaScript localStorage 변경이 로컬 미커밋으로 진행 중이다. 다음 작업자는 반드시 `git status --short --branch`, `git log -3 --oneline`, `git fetch origin`으로 상태부터 확인한다.
- 기존 씬별 입력 매핑, 공개 저장소 정책, Bunny/input.json.example 제거 및 빌드 산출물 제외 변경은 보존한다. 화면/Canvas는 항상 480×272다.

## 이번 변경 내용

- `src/runtime/graphics3d.c/.h`, `src/runtime/js_runtime.c`: CPU 3D 렌더러에 정점 법선, transform 역스케일/회전 법선 처리, 법선 없는 면의 face normal 생성, unlit/Lambert/toon 셰이더, material base/light color와 ambient/diffuse/light direction 파싱을 추가했다. BMP 텍스처, near/far clipping 및 깊이 버퍼 기존 구현은 유지한다.
- `examples/hello-web/libs/Web2PSP.js`: 작은 Wavefront OBJ (`v/vt/vn/f`, 음수 인덱스, fan triangulation) parser/file loader와 선형 keyframe transform 보간 헬퍼 추가.
- `examples/3d-textured/`: OBJ와 BMP를 읽어 Lambert material로 렌더링하고 keyframe 회전을 시연하도록 갱신했다.
- `src/runtime/js_runtime.c`: 프로젝트별 기존 파일 저장 API를 전역/`window.localStorage`의 `getItem`, `setItem`, `removeItem`, `clear`, `key`, `length`로 연결했다. 로컬 저장은 기존 stable project ID namespace를 사용한다. 원격 저장과는 현재 연결되어 있지 않다.
- `scripts/precompile_project.js`: 사용자 프로젝트 루트에 이미 설치된 `esbuild`, `@babel/core`, `@babel/preset-env`를 사용해 로컬 정적 script dependencies를 bundle하고 modern syntax를 ES5 대상으로 변환한다. `node_modules` 자체는 EBOOT에 복사하지 않는다. Node built-ins, dynamic require, polyfill 없는 Node/browser API는 지원하지 않는다.
- `Web2PSP.sh --offline --build PROJECT`: 다운로드/설치 없이 로컬 도구만 사용하고 remote/CDN script 참조를 거부한다. `PROJECT/server/`가 있을 때 대화형 y/n을 묻고, 선택한 파일은 프로젝트 번들 데이터로만 넣는다. PSP에서 Node 서버는 실행되지 않는다.
- `scripts/bundle_project.py --include-server yes|no`: EBOOT 번들에서 root `server/` 포함을 제어한다.

## 원격 Wi-Fi 저장 미결 사항

Wi-Fi remote save 구현은 PSP 네트워크/TLS 라이브러리, endpoint URL, 인증 방식, API 계약이 아직 정해지지 않아 구현하지 않았다. 서버 폴더를 EBOOT에 포함하는 옵션은 서버를 구동하지 않는다. 원격 저장을 이어가려면 사용자가 base URL, 인증(예: token 방식/키 전달), HTTP method/endpoint, JSON 형식 및 TLS 요구사항을 제공해야 한다. 구현할 때 로컬 `localStorage` 저장파일과 원격 저장소를 파일/키 namespace 모두 분리하고, 기본적으로 데이터 자동 병합·덮어쓰기를 하지 않도록 설계한다.

## 검증

- `./tests/run_host_tests.sh`: C renderer/runtime, Duktape 3D+localStorage JS tests, Python packaging/analyzer/save ID tests 수행. 최근 전체 실행은 통과했고 Python test count는 14다.
- `node --check scripts/precompile_project.js` 성공. 임시 `node_modules` 도구체인으로 local ESM dependency → esbuild bundle → Babel transform → HTML rewrite 및 server 제외 흐름도 통합 확인했다.
- `bash -n Web2PSP.sh scripts/build.sh`, `git diff --check`를 최종 반영 전에 다시 실행한다.
- PSPDEV/PSPSDK와 PPSSPP가 없어 PSP target build/EBOOT 실행은 검증하지 못했다. 이를 완료했다고 말하지 않는다.

## 다음 단계

1. 작업 트리를 점검하고 전체 테스트/문법/diff 검사를 다시 실행한다.
2. README, `docs/3d-rendering.md`, 예제 설명이 현재 구현 범위를 정확히 반영하는지 확인한다.
3. 변경 내용 검토 후 승인된 기존 저장소 권한 범위에서 main에 commit/push하고 `git fetch origin`, `git status --short --branch`로 동기화 확인.
4. 사용자에게 변경 commit과 PSP 타깃 미검증을 알리고, remote Wi-Fi save를 원하면 endpoint/auth/protocol을 확인한다.
