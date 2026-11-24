# ADR 0008 — GraphicsSDK와 Surface 경계

상태 **설계 결정 · P5-01 제품 화면 밖 경로 적용**. 결정일 **2026-11-24**.

## 결정

- Core는 불변 display list와 논리 자원 ID를 발행한다. 독립 GraphicsSDK 어댑터가 고정한 `GraphicsSDK::Core`를 사용해 명령을 GPU 자원과 제출로 변환한다. OS 창과 Surface의 네이티브 핸들은 호스트가 소유한다. 어댑터는 호스트가 전달한 대상과 그 수명 아래에서 대상 조회·획득·제출·표시·리사이즈를 관리한다.
- 장치 및 대상별로 필요한 포맷·기능·Surface 지원을 확인한다. 요청한 조합을 지원하지 않으면 호출자가 식별할 수 있는 오류를 반환한다. Windows D3D12 offscreen을 첫 연결 대상으로 삼는다. WARP는 명시적으로 선택한 검증 경로로 운영한다.
- 제출한 프레임의 draw 자원·texture·atlas·임시 버퍼를 펜스 완료까지 보유한다. 명령·자원의 장치와 대상 세대를 검증하고, 제출 실패 시 준비 중이던 기록과 참조를 정리한다. 리사이즈·장치 재생성 시 이전 장치·대상에 속한 핸들을 거부하고 CPU 문서와 자원 descriptor로 다시 구성한다. 표시 경로는 대상별 획득·표시와 리사이즈 전 획득 참조 해제 계약을 검증한다.

Core에서 직접 네이티브 백엔드를 쓰는 구성, CPU 참조 렌더러 및 SDK 어댑터를 비교했다. 독립 어댑터에 장치·대상 수명과 오류 변환을 집중시키고 CPU 재생을 화면 밖 정합성 검사에 사용한다. 어댑터가 지원 조합별로 자원 수명과 오류 경로를 검증해야 한다. [렌더 기록 결정](0005-rendering.md) · [SDK 공개 계약](../GRAPHICSSDK_CONTRACT.md)

## 근거와 잠정 항목

안정 SDK pin의 공개 헤더에서 Win32/Xcb Surface와 swapchain 지원 조회·생성·획득·표시·크기 조절 계약을 확인했다. P3-06 Release 실행은 D3D12 하드웨어·WARP의 화면 밖 참조 픽셀, hardware validation, WARP 장치 재생성을 확인했다. 서로 다른 크기의 두 offscreen 프레임을 대기 전에 제출하고 펜스 완료와 최종 자원 해제를 검증했다. [고정 SDK와 업데이트 규칙](../GRAPHICSSDK_COMPATIBILITY.md) · [P3-06 재검증](../research/PHASE3_PLATFORM_TOOLING_ADRS.md)

P5-01은 독립 제품 타깃에서 D3D12 장치·기능 협상과 RGBA8 불투명 사각형을 검증했다. 첫 경로는 프레임마다 펜스 완료를 기다리고 전체 이미지를 읽는다. 미지원 명령은 오류를 반환하며, 명시적으로 허용한 호출은 Mock 기록을 받을 수 있다. [제품 경로와 증거](../SDK_RENDERER.md)

실제 Windows 표시·swapchain과 수명 전환, 하드웨어 장치 손실, Viewport의 외부 GPU 자원·큐 공유, Linux Vulkan·macOS Metal은 잠정이다. Viewport 공유는 장치·포맷·동기화·소유권을 고정한 조합별 검증을 요구한다. 그 전에는 P3-07에서 독립적인 offscreen 대상으로 합성 경계를 평가한다.

## 재검토 조건

P3-07 Editor Shell에서 Viewport의 크기 변경·제거·재생성, 이전 대상 거부와 UI 합성을 확인한다. 제품 채택을 위해 실제 표시와 리사이즈 뒤 펜스·참조 해제, 손실 복구 및 지원 OS·backend 조합을 검증한다. 새 SDK pin에는 공개 API 차이와 동일 조건의 CPU·GPU·설치 소비자 회귀 결과를 남긴다. 수명과 오류를 이 경계로 표현할 수 없는 지원 조합이 나오면 어댑터 계약을 재검토한다. [선택 API 확인 과제](README.md#선택-api-확인-과제)
