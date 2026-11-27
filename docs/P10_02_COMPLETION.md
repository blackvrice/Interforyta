# P10-02 최적화 평가 완료 — 2026-11-27

**판정: 완료 (Windows 고정 제품 workload와 후보 평가 범위).** 로드맵의 P10-02 완료 기준인 동일 workload·이미지 대조, 전/후 비교, 메모리/복잡도 비용, 채택/미채택 및 실패 보존을 충족했다. 채택이 반드시 모든 후보를 활성화하는 것을 의미하지 않는다. 측정 범위는 Windows D3D12 WARP와 GTX 1660 SUPER(621.01), SDK pin `9ae01bb7cd7d5dae23f1064b20ee6641e0117848`이다.

## 최종 선택

| 후보 | Settings | Game | Media | 근거 |
|---|---|---|---|---|
| 합성 타깃 재사용 | opt-in 채택 | no-op | no-op | [합성](COMPOSITION_TARGET_REUSE.md) |
| Upload Buffer 재사용 | opt-in 채택 | opt-in 채택 | strict USER gate 실패 → 채택 보류 | [Upload](UPLOAD_BUFFER_REUSE.md) · [GUI handle](MEDIA_GUI_HANDLE_DIAGNOSTIC.md) |
| Command List 재사용 | 미채택(팝업/WARP) | 미채택(WARP 전체 CPU) | smoke만 | [Command](COMMAND_LIST_REUSE.md) |
| Clipped glyph batching | 제품 no-op, 독립 GTX gate 미달 | 제품 no-op | 제품 no-op | [독립 benchmark](PREPARATION_OPTIMIZATION.md) |
| Prepared geometry | opt-in 채택 | 미채택(CPU 후퇴) | smoke만 | [geometry](PREPARATION_OPTIMIZATION.md) |
| Settings layout reuse | 미채택(전체 CPU) | 해당 없음 | 해당 없음 | [layout](PREPARATION_OPTIMIZATION.md) |

기본 renderer 및 앱 경로는 변경하지 않았다. 선택적 사용 옵션은 Settings `--reuse-composition-targets --reuse-upload-buffers --reuse-prepared-geometry`, Game `--reuse-upload-buffers`이며 양 장치에서 실제 조합 correctness/smoke를 검증했다. 성능 개선율은 각 독립 후보의 paired 측정값이며 합산하지 않는다.

## 검증과 원자료

완결된 본 제품 A/B **68쌍 · 28,480 Present · 1,869,787,840 pixel checks** (합성 Settings 8쌍, Upload 20완료쌍, Command 16쌍, geometry/layout 24쌍). 실패/미완료 pair, no-op/smoke, 진단 및 독립 clipped benchmark 8쌍·640 offscreen frames는 이 합계에 섞지 않는다. 이전 보고서의 환경·receipt와 현재 raw를 구분하며, 각 후보의 같은 실행 파일·환경·참조 지문·workload를 검증했다. 마지막 전체 Release 120/120, ASan 집중 16/16, Core-only 설치 소비자 6/6; WARP 및 GTX validation-on 전용 픽셀/수명 회귀. [최종 원자료·SHA](../benchmarks/results/phase10/2026-11-27/preparation-final-01/manifest.json).

## 완료 범위와 남은 작업

- P10-02는 **최적화 후보 평가/판정** 완료다. Media의 기존 GDI/USER strict gate는 실패/미완료 상태이고, WARP 감소 원인 분리(디코더 단독 재현)와 GTX 증가 원인 미확정을 그대로 보존한다. Media의 추가 최적화 채택 및 장시간 acceptance를 완료로 표시하지 않는다. [GUI 진단](MEDIA_GUI_HANDLE_DIAGNOSTIC.md).
- P10-01 전체 플랫폼 기준선, P9-06 실제 surface-churn 및 전문 앱 통합 수용, P7 실제 입력/a11y, P10-03~07 플랫폼/배포/릴리스 gate는 별도 미완료다. 이 완료는 G9/G10 통과, Linux/macOS 성능, 모든 제품 또는 경쟁 SDK 대비 성능 우위를 뜻하지 않는다.
- P10-03은 다음 우선 관리 과제이며 이번 요청에서는 착수하지 않았다. 원래 SDK pin과 GraphicsSDK 별도 저장소/읽기 전용 Sandbox를 유지한다.
