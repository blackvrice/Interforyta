# P2-11 GraphicsSDK 렌더러 어댑터 검증 규약

`dependencies.lock.json`의 stable SDK를 별도 snapshot에서 검증하고 `GraphicsSDK::Core` 공개 API를 사용한다. 입력은 기존 UI 후보의 `Frame.paint`다. 이번 실험의 `push_clip`, `pop_clip`, `image` 확장은 중첩 사각 clip과 RGBA 이미지의 사례를 표현한다.

| 항목 | 통과 조건 |
|---|---|
| UI 명령과 geometry | 사각형·이미지·글리프를 인덱스 quad로 변환한다. viewport와 부모 clip을 교차하고 겹친 요소 순서를 보존한다. 서로 인접하고 clip과 atlas 페이지가 같은 quad만 병합한다. |
| 텍스트·텍스처 | DirectWrite가 배치한 영문·한글 glyph run에서 바이너리 coverage를 생성한다. 이미지와 글리프 atlas를 업로드하며 pitch와 resource transition을 지킨다. |
| 픽셀 기준 | CPU mock은 픽셀 중심, 원본 atlas texel, clip과 blend를 직접 계산한다. 읽어낸 RGBA를 전체 검사한다. 무합성 채널은 정확히 일치해야 하며 부분 alpha 이후 RGB는 UNorm 반올림 차이 1을 허용한다. 안정 SDK의 alpha 채널은 마지막으로 적용한 source alpha를 사용한다. |
| 수명 및 크기 변경 | 제출 직후 앱의 command list·vertex/index·atlas/target 소유권을 놓는다. 크기가 다른 두 제출을 대기 전에 큐에 넣고 두 fence와 readback을 따로 검증한다. fence 이후 리소스와 pending submission 수가 0이어야 한다. |
| GPU 시간 조회 | capability가 있으면 별도 pass에서 timestamp로 render pass 시작·끝을 재고 결과 픽셀이 같은지 확인한다. 기능이 없으면 값은 null이다. |
| 실패와 복구 | 잘못된 clip·이미지·색 입력을 GPU 제출 전에 거부하며 이후 정상 프레임을 제출할 수 있어야 한다. 확인 가능한 장치 제거 API로 별도 WARP 프로세스의 장치를 제거하고, 손실과 이전 세대의 fence를 거부한 뒤 CPU 자원에서 프레임을 복구한다. |

하드웨어 D3D12, WARP, 하드웨어 D3D12 validation을 독립 실행한다. 실제 장치 제거는 WARP 실험에 한정한다. offscreen readback을 검증하며 현재 사용자 데스크톱이나 창을 전환하지 않는다. swapchain과 표시 경로, 다른 backend, 컬러 글리프·DPI·상시 atlas 캐시는 후속 제품 과제다.
[DirectWrite glyph callback](https://learn.microsoft.com/en-us/windows/win32/api/dwrite/nf-dwrite-idwritetextrenderer-drawglyphrun) · [DirectWrite glyph 분석](https://learn.microsoft.com/en-us/windows/win32/api/dwrite/nf-dwrite-idwritefactory-createglyphrunanalysis)
