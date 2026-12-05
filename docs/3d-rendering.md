# Web2PSP 소프트웨어 3D 렌더러

Web2PSP는 고정 480×272 Canvas 표면에 CPU 소프트웨어 삼각형 래스터라이저를 제공합니다. 지원 범위는 제한된 메시·텍스처·셰이더 API이며 **WebGL 구현이나 Three.js 호환 백엔드가 아닙니다.** Three.js `WebGLRenderer`, GPU 셰이더, 카메라 회전, 복수 조명, 그림자, 스키닝, 전체 애니메이션/로더 생태계는 제공하지 않습니다.

## 메시, 텍스처와 재질

```javascript
var texture = Web2PSP.loadBMP("assets/icon.bmp");
var mesh = {
  vertices: [-1, -1, 0, 1, -1, 0, 0, 1, 0],
  uvs: [0, 1, 1, 1, 0.5, 0],
  normals: [0, 0, 1, 0, 0, 1, 0, 0, 1],
  indices: [0, 1, 2],
  texture: texture,
  material: {
    shader: "lambert",         // "unlit", "lambert", or "toon"
    color: "#ffffff",           // base color multiplier
    lightColor: "#fff2d0",      // one directional light
    lightDirection: [0, 0, 1],  // direction from surface toward the light
    ambient: 0.2,
    diffuse: 0.8
  }
};

Web2PSP.begin3D({
  fov: 60,
  near: 0.1,
  far: 100,
  camera: [0, 0, 0],
  clearColor: "#101820"
});
Web2PSP.drawMesh3D(mesh, {
  position: [0, 0, 4],
  rotation: [0, 0.2, 0], // radians; Euler X, Y, Z order
  scale: [1, 1, 1]
});
```

`begin3D(options)`는 카메라 위치와 clear 색을 설정하고 깊이 버퍼를 초기화합니다. `fov`는 세로 시야각 20–120도, `near`는 0.01 이상, `far`는 `near`보다 크고 최대 10,000입니다. 카메라는 +Z 방향을 바라보며 카메라 회전은 아직 제공하지 않습니다. `clearColor`를 생략하면 Canvas를 투명하게 지웁니다.

메시에는 최대 128개 정점과 최대 384개 인덱스(삼각형 128개)를 사용할 수 있습니다. `vertices`는 필수 xyz 배열입니다. `uvs`, `normals`, `indices`는 각각 정점당 UV 두 숫자, 정점당 법선 xyz 세 숫자, 삼각형 인덱스입니다. UV/법선을 생략할 수 있습니다. 법선이 없으면 삼각형별 face normal을 생성하고, transform에서는 역스케일과 Euler 회전을 적용합니다.

셰이더는 `unlit`(기본값), 단일 방향광 `lambert`, 그리고 3단계 명암 `toon`입니다. 재질의 색/빛 색상은 지원 CSS 색 문자열을 받습니다. `ambient`/`diffuse`는 0–1 범위입니다. Lambert/toon 재질은 유효한 0이 아닌 `lightDirection`이 필요합니다. 재질 색은 텍스처와 곱해지고, 텍스처·재질 알파는 Canvas source-over 방식으로 합성됩니다. 이는 픽셀 단위의 CPU 셰이딩이지 임의 GLSL 셰이더나 완전한 물리 기반 재질 모델이 아닙니다.

텍스처는 현재 `Web2PSP.loadBMP()`에서 읽은 비압축 24/32-bit BMP, 최대 512×512만 지원합니다. UV는 0–1 범위가 권장되고 가장자리는 clamp, 필터는 bilinear이며 투영 후 원근 보정으로 보간합니다. 화면 바깥 삼각형과 near/far 평면은 클리핑하고 역깊이 버퍼로 가림을 판정합니다.

## OBJ와 keyframe 헬퍼

[`examples/hello-web/libs/Web2PSP.js`](../examples/hello-web/libs/Web2PSP.js)는 작은 OBJ 텍스트에 대해 `Web2PSP.parseOBJ(text)`와 `Web2PSP.loadOBJ(path, options)`를 제공하며, `v`, `vt`, `vn`, `f` 레코드, 양수/음수 인덱스 및 fan 삼각분할을 처리합니다. OBJ 재질 라이브러리(MTL), 그룹별 재질, 곡선/다른 레코드, 외부 파일 다운로드는 지원하지 않습니다. 출력은 런타임 128 정점/384 인덱스 한도에 맞춰 제한됩니다.

`Web2PSP.createKeyframeAnimation(keyframes, options)`는 정렬된 시간 키프레임 간 `position`, `rotation`, `scale`을 선형 보간합니다. 호출자가 프레임 시각을 전달하고 반환된 pose를 `drawMesh3D` transform에 넣습니다. 이 헬퍼는 시간 재생기, easing, skeletal animation, interpolation curve, scene graph가 아닙니다.

## 로컬 node_modules와 오프라인 빌드

프로젝트 루트에서 `npm install --save-dev esbuild @babel/core @babel/preset-env`를 실행하면 빌드 도구가 그 `node_modules`를 사용해 HTML의 로컬 외부 스크립트 엔트리와 정적 import/require 의존성을 묶고 ES5 대상으로 변환한 결과를 EBOOT에 넣습니다. `node_modules` 디렉터리 자체는 EBOOT에 복사되지 않습니다. CDN/remote script, 동적 require, Node 전용 내장 모듈(`fs`, `net`, `http` 등), polyfill 없는 런타임 API와 regenerator 런타임이 필요한 async/generator 문법은 지원되지 않습니다. Duktape는 PSP 안에서 Node.js를 실행하지 않습니다. 빌드 시 Node.js와 PSPDEV/PSPSDK가 필요합니다. `Web2PSP.sh --offline --build PROJECT`는 이미 설치된 로컬 도구/패키지만 사용하며 `server/`, WebSocket 사용/의존성, remote/CDN `<script>`가 발견되면 PSP 툴체인 검사보다 먼저 오류를 내고 빌드를 중단합니다.

오프라인이 아닌 프로젝트에 `server/` 디렉터리가 있으면 대화형 빌드에서 이를 EBOOT 데이터 번들에 포함할지 y/n으로 선택합니다. 오프라인 빌드는 `server/`가 있으면 바로 거부합니다. 포함한 서버 코드는 PSP에서 실행되지 않는 파일 데이터일 뿐입니다. Wi-Fi 원격 저장에는 별도로 접근 가능한 HTTP(S) 서버의 주소, 인증 정책과 프로토콜, PSP 네트워크/TLS 구현이 필요합니다. 그 설정이 없으므로 이 기능은 아직 연결되어 있지 않으며, 프로젝트 로컬 저장소와도 별도 namespace로 설계해야 합니다.

## 성능과 검증

메시/정점 수를 작게 유지하세요. 화면 넓은 면이나 많은 삼각형은 PSP CPU에서 느릴 수 있습니다. 실행 예제는 [`examples/3d-textured/index.html`](../examples/3d-textured/index.html)이며 local OBJ, BMP texture, Lambert material, keyframe rotation을 사용합니다. 호스트 회귀 테스트는 `tests/test_graphics3d.c`와 `tests/test_js_runtime.c`에서 래스터화, 텍스처/깊이 및 JS 바인딩을 검증합니다. 호스트 테스트 통과는 PSP 타깃 성능·정확도나 PPSSPP 동작을 보증하지 않습니다.
