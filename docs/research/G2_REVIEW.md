# G2 검토 — CONDITIONAL

2026-11-23에 보관된 Phase 2 결과와 새 Windows x64 MSVC Release 실행으로 G2를 검토했다. 세 독립 작성 후보와 공통 화면·이벤트·상태 정확성, 별도 엔진·플랫폼 실험은 확인했다. 후보 전체를 같은 조건으로 비교할 작성·수정 생산성과 통합 비용 표본은 부족하다. Phase 3의 독립 비교와 위험 검증을 진행하고 최종 승인에 필요한 판단은 보류한다. [원본 G2 기준](../PROJECT_BRIEF.ko.md#phase-2-통과-기준) · [새 실행 증거](../../benchmarks/results/phase3/2026-11-23/review-01/audit.json)

| 항목 | 판정 | 확인한 범위와 제약 |
|---|---|---|
| 독립 후보·기능 | PASS | Builder, DSL, Hybrid 세 작성 방식의 별도 엔진과 중첩 6경로 456프레임을 검증했다. AST/AOT와 copy/shared는 DSL 내부 실행 대안이다. 새 빌드에서 기본·중첩·변경·동적 목록 acceptance를 재실행했다. [P2-12](P2_12_COMPARISON_REPORT.md) |
| 작성·수정 및 비용 | CONDITIONAL | C2는 60빌드와 864프레임에서 C++·DSL·외부 스타일의 수정 표면·검출·복구 비용을 보여 준다. 216프로세스의 요청 바이트는 등록한 모델 메모리 범위다. 후보 전부의 공통 엔진 메모리 및 독립 작업자의 실제 편집·진단 시간은 비었다. [C2](CONTROLLED_CHANGE_REPORT.md) · [메모리](MODEL_MEMORY_PILOT_REPORT.md) |
| 컴포넌트 수명·State | PASS | retained/immediate의 수명과 효과, 네 상태 모델의 알림·해제·작업자 전달을 각각 재실행했다. 제품 기본 모델의 선택은 후속 비교가 필요하다. [수명](LIFECYCLE_STUDY_REPORT.md) · [상태](STATE_MODEL_REPORT.md) |
| Layout·Rendering | PASS | 순수 레이아웃·Windows Flex와 글꼴, 네 CPU 렌더링 경로와 픽셀·부분 복구 검사를 재실행했다. 전체 GPU 장면 비용과 크로스플랫폼 글꼴 검증은 남았다. [레이아웃](FLEX_LAYOUT_REPORT.md) · [렌더링](RENDERING_STRUCTURE_REPORT.md) |
| GraphicsSDK | PASS | 고정 SDK `9ae01bb`로 하드웨어 D3D12·WARP 화면 밖 렌더링과 WARP 손실 복구를 재검증했다. 하드웨어의 새 실행은 6프레임·738,093 RGBA 픽셀을 확인했다. 제품 swapchain 및 Vulkan·Metal 통합은 비어 있다. [SDK 실험](SDK_RENDERER_REPORT.md) · [SDK 고정 기준](../GRAPHICSSDK_COMPATIBILITY.md) |
| 플랫폼·IME·접근성 범위 | PASS | Windows 격리 데스크톱에서 논리 입력, 포커스·캡처, IME 메시지 경계, UI Automation 의미 구조를 검증했다. 실제 한국어 조합 세션·스크린 리더·Linux·macOS는 후속이다. [플랫폼 연구](PLATFORM_INPUT_REPORT.md) |

G2 판단은 기존 비용의 적용 범위와 후보 공통 비교 가능성을 기준으로 했다. P1-C의 실제 모니터 표시·외부 입력, R3 전경·배경·최소화, 독립 참여자 자료는 각 작업 ID에서 관리한다. 표시 결과와 GPU 전송량은 성능·플랫폼 결정에, 독립 참여군 자료는 작성 편의성·최종 점수에 직접 영향을 준다. 독립 비교 실험과 설계 초안은 이 자료를 기다리는 동안 진행한다. [P1-15 중간 종합](PHASE1_SYNTHESIS_REPORT.md) · [작업별 상태](../ROADMAP_STATUS.md)

새 G2 대상 CTest 21개와 별도 물리 D3D12 화면 밖 시험이 통과했다. 기존 C2 보관본의 60개 빌드·864프레임과 등록 감사 인덱스 10개의 해시를 다시 확인했다. P2-12 전체 감사의 2,418개 항목 수는 당시 기록이다. [감사와 원자료](../../benchmarks/results/phase3/2026-11-23/review-01/audit.json) · [Phase 3 평가](PHASE3_ASSESSMENT.md)
