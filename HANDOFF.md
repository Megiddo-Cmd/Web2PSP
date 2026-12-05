# Web2PSP 작업 인수인계

## 저장소와 작업 기준

- 공개 저장소: `https://github.com/Megiddo-Cmd/Web2PSP`
- 저장소 작업 복사본: `/tmp/Web2PSP-public`
- 이전 원본 작업 폴더: `/tmp/web2psp_review`
- 기준 브랜치: `main`; 이 세션에서 시작할 때 원격/로컬 HEAD는 `5f1402f` (`Add scene-specific input conversion and clean examples`)였습니다.
- 먼저 `git status --short --branch`, `git log -3 --oneline`, `git fetch origin`으로 현재 상태와 이미 반영된 커밋을 확인하세요. 새 세션에서 현재 작업이 커밋/푸시됐는지 추정하지 말고 Git 상태로 판별하세요.

## 기존 요구사항 중 보존할 것

- Canvas/화면은 480×272로 고정.
- `examples/hello-web/libs/Web2PSP.js`의 `convertInput(mapper, mapping)`을 포함한 씬별 입력 매핑과 이전 저장소 정리 변경은 유지.
- 공개 저장소에서 Bunny 예제와 `input.json.example`, 빌드 산출물은 제외된 상태를 보존.
- PSPDEV/PSPSDK 및 PPSSPP가 이 환경에는 없습니다. 호스트에서만 테스트 가능하며, 타깃 빌드/기기 실행을 검증했다고 말하면 안 됩니다.

## 이번 3D 구현 범위

브라우저 WebGL 또는 Three.js 전체를 구현했다고 주장하지 않습니다. CPU에서 제한된 메시를 고정 Canvas surface에 래스터화하는 API를 추가했습니다.

- `src/runtime/graphics3d.c/.h`: 화면 삼각형 래스터라이저, 화면 경계 제한, 역깊이(z) 버퍼, 원근 보정 UV 보간, ARGB 텍스처의 bilinear sampling 및 alpha 합성.
- `src/runtime/js_runtime.c`: `Web2PSP.begin3D(options)` 및 `Web2PSP.drawMesh3D(mesh, transform)` 브리지. 메시 정점은 카메라 기준 +Z 방향, 로컬 translation/XYZ Euler rotation(라디안)/scale 지원. near/far 평면 클리핑 포함.
- 텍스처는 `Web2PSP.loadBMP()` 결과만 받음: 현재 uncompressed 24/32-bit BMP, 최대 512×512.
- 정점 최대 128개, 인덱스 최대 384개. 카메라 회전, WebGL, Three.js `WebGLRenderer`, 셰이더/조명/재질, CDN/network 로딩, mipmap, backface culling, 타깃 성능 검증은 지원하지 않음.
- `begin3D` 기본 clear 색은 투명. `clearColor`를 지정하면 해당 색으로 surface를 지우며 매 호출 깊이 버퍼를 초기화.
- 설명 및 한계: `docs/3d-rendering.md`; 예제: `examples/3d-textured/index.html` 및 `assets/icon.bmp`.

## 빌드/테스트 연결

- `src/runtime/Makefile`: `graphics3d.o` 포함 및 헤더 의존성 추가.
- `scripts/build.sh`: 새 `.c/.h` staging 및 build report 3D 설명 추가.
- `tests/run_host_tests.sh`: standalone 3D 테스트 및 JS 통합 테스트 링크 목록 갱신.
- 단위 테스트: `tests/test_graphics3d.c`; JS 통합 테스트: `tests/test_js_runtime.c`.

## 마지막 검증 결과

`./tests/run_host_tests.sh`를 실행해 C HTML/graphics/graphics3d/input/audio/storage 테스트, Duktape JS 통합 테스트, Python 테스트 13개, Python 문법 컴파일 및 셸 문법 검사를 통과했습니다. 마지막 실행 출력에는 `Ran 13 tests ... OK`가 있었습니다. `git diff --check`도 통과했습니다.

PSP 타깃 도구 확인 결과 `psp-gcc`와 `psp-config`가 없었습니다. PSP 빌드와 PPSSPP/실기 테스트는 미검증입니다.

## 다음 작업자 체크리스트

1. `git status --short --branch`와 `git log -3 --oneline`으로 현재 작업 트리 및 기존 반영 여부 확인.
2. 변경이 남아 있으면 `./tests/run_host_tests.sh`와 `git diff --check`를 다시 실행.
3. 현재 3D API의 제한(특히 카메라 회전/Three.js 미지원)과 PSP 미검증을 README 및 사용자 설명에서 과장 없이 유지.
4. 사용자가 요청한 원격 저장소 갱신 권한은 이전 요청에서 주어졌습니다. 작업이 아직 커밋되지 않았다면 변경 사항을 검토해 커밋/푸시하고, 완료 후 `git fetch origin` 및 `git status --short --branch`로 원격 추적 상태를 확인하세요.
5. 새 추가 기능이 필요한 경우 우선 별도의 테스트를 추가하고, PSPDEV/PPSSPP 검증 환경이 없는 제한을 명확히 하세요.
