# Web2PSP 소프트웨어 3D 렌더러

Web2PSP는 고정 480×272 Canvas 표면에 CPU 소프트웨어 삼각형 래스터라이저를 제공합니다. 이 기능은 제한된 메시와 텍스처 렌더링 API이며 **WebGL 구현이나 Three.js 호환 백엔드가 아닙니다.** Three.js `WebGLRenderer`, 조명·셰이더·재질 시스템, 애니메이션/로더 생태계, 원격 CDN 로딩은 지원하지 않습니다.

## API

```javascript
var texture = Web2PSP.loadBMP("assets/icon.bmp");
var mesh = {
  // xyz 세 좌표가 한 정점입니다. 카메라 앞 방향은 +Z입니다.
  vertices: [-1, -1, 0, 1, -1, 0, 0, 1, 0],
  // 정점마다 정규화된 [u, v]. 생략하면 (0, 0)을 사용합니다.
  uvs: [0, 1, 1, 1, 0.5, 0],
  // 삼각형별 정점 인덱스. 생략하면 vertices를 3개씩 순서대로 사용합니다.
  indices: [0, 1, 2],
  texture: texture
};

function frame() {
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
}
```

`begin3D(options)`는 카메라/클리어 색을 설정하고 깊이 버퍼를 초기화합니다. `fov`는 세로 시야각(20–120도), `near`는 0.01 이상, `far`는 `near`보다 크고 최대 10,000이어야 합니다. `camera`는 위치 `[x,y,z]`이고 카메라 회전은 아직 제공하지 않습니다. 카메라는 +Z 방향을 바라봅니다. `clearColor` 생략 시 Canvas를 투명하게 지웁니다. 투명/불투명 문자열 색은 기존 CSS 색 파서의 범위를 따릅니다.

`drawMesh3D(mesh, transform)`은 `begin3D` 이후 호출합니다. 메시 정점은 최대 128개, 인덱스는 최대 384개(삼각형 128개)입니다. `vertices`, `uvs`, `indices`, `position`, `rotation`, `scale`은 일반 JavaScript 숫자 배열이어야 합니다. 텍스처는 `Web2PSP.loadBMP()` 결과만 받으며 현재 비압축 24/32-bit BMP, 최대 512×512를 지원합니다. UV는 0–1 범위가 권장되며 가장자리 고정(clamp) 및 bilinear 필터링을 사용하고, 투영 뒤 원근 보정으로 보간합니다. 알파는 Canvas 표면에 source-over로 합성합니다.

CPU에서 삼각형을 화면 영역에 클리핑하고 near/far 평면을 잘라내며, 역깊이 버퍼로 가림을 판정합니다. 회전된 메시의 법선, 백페이스 제거, 조명, 안개, 스키닝, mipmap, 래스터 가속은 없습니다. 넓은 화면을 덮는 메시와 많은 삼각형은 PSP에서 느릴 수 있으므로 메시/정점 수를 작게 유지하세요. Canvas 2D API는 같은 표면에 오버레이를 그릴 수 있습니다.

실행 가능한 예제는 [`examples/3d-textured/index.html`](../examples/3d-textured/index.html)입니다. 호스트 회귀 테스트는 `tests/test_graphics3d.c`와 `tests/test_js_runtime.c`에서 래스터화, 텍스처 샘플, 깊이 가림 및 JavaScript 바인딩을 다룹니다. 호스트 테스트 통과는 PSP 타깃 성능/정확도나 PPSSPP 동작을 보증하지 않습니다.
