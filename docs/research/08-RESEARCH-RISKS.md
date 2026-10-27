# 위험 및 불확실성

| 위험 | 영향 | 확인/완화 | 재검토 시점 |
|---|---|---|---|
| SDK 개발 중 API/ABI 변경 | adapter 파손 | exact pin/함께 재빌드/latest 별도 CI | pin 업데이트 |
| SDK Metal 미구현 | macOS GPU 목표 미달 | mock/headless와 플랫폼 상태 분리 | Metal 공개 API 확보 |
| framework/font/backend 불일치 | 성능 비교 왜곡 | pixel/result gate, 별도 그룹 | 첫 GPU 비교 |
| AI 사전 지식 편향 | productivity 편향 | prompt/attempt 기록, 사람군 별도 | 반복 연구 |
| 생산성 stopwatch 부재 | TTFA/TFC 추정 불가 | null 유지, 다음 trial 계측 | 통제 실험 |
| IME 문자열 출력과 composition 혼동 | 한국어 제품 품질 오판 | OS composition/caret 시험 | text phase |
| 접근성 API와 실제 bridge 혼동 | screen reader 미동작 | 실제 role/focus 관찰 | OS adapter |
| 경쟁 코드를 core에 편입 | 라이선스/설계 오염 | .deps 격리, notice 보존 | 배포 audit |
| CPU mock timing을 GPU로 해석 | 잘못된 성능 결론 | metric scope 명시/null | 모든 보고 |
| 설계 후보 완성도 차이 | 잘못된 최종 선택 | 같은 feature gate 전 최종 점수 보류 | Phase 3 |

SDK 원본에 세션 시작 전 `tests/VulkanAllocationBenchmarkTests.cpp` 수정과 `.idea/editor.xml`
미추적 파일이 있었다. 이를 보존하며 새 실험은 pin의 깨끗한 별도 snapshot을 사용한다.
현재 성능 우수성, Qt/Slint 대체 가능성 또는 제품 수준 크로스플랫폼 지원을 주장하지 않는다.
