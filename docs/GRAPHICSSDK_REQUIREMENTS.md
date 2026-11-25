# SDK 연동 시 추가 확인·요구

현재 SDK를 수정하지 않는다. 아래는 UI 제품 기능을 위한 검토 목록이며 모두 SDK 결함을 뜻하지 않는다.

| ID | 요구/확인 | 현재 상태 | GraphicsUI 대응/검증 |
|---|---|---|---|
| SDK-01 | Metal 및 macOS 실제 GPU 경로 | 현재 SDK Metal 미구현 | headless 유지, 지원 확보 전 macOS GPU 완료 금지 |
| SDK-02 | 폰트 atlas upload/alpha blending | P5-04에서 Windows DirectWrite 아틀라스와 source-over를 검증 | WARP·하드웨어 픽셀, COLR v0·누락·확장·캐시 재사용 확인. 고품질 글꼴 렌더링과 플랫폼 확대는 후속 검증 |
| SDK-03 | rounded/path clipping | scissor 공개, stencil/path clip 없음 | geometry tessellation/offscreen 대안 비교 후 필요 API 정리 |
| SDK-04 | partial atlas upload 효율 | 공개 buffer-to-texture 전체 copy 중심 | upload byte 측정 후 부분 갱신 요구 여부 결정 |
| SDK-05 | video/3D texture 공유와 동기화 | P5-07에서 동일 D3D12 장치·그래픽스 큐의 불변 RGBA8 Viewport를 CPU 왕복 없이 합성 | 다른 큐·장치 및 native video/3D 텍스처를 위한 공유 핸들·펜스·포맷 정책 미정 |
| SDK-06 | shader 다중 backend 배포 | DXBC bootstrap, SPIR-V 입력 존재 | validated shader 자산·컴파일 toolchain 선정; Core에 compiler 의존 금지 |
| SDK-07 | loss/resize/in-flight 자원 | P5-06에서 D3D12 제출 보유·리사이즈와 장치 복구. P5-07에서 Present 직후 리사이즈, 복구 후 이전 Viewport 거부와 사용자 데스크톱 표시 확인 | 복구 뒤 데스크톱 표시의 자동 계측은 결측 |
| SDK-08 | GPU timestamp/diagnostic 범위 | API와 caps 존재 | UI pass 구간 정의, 미지원은 null |
| SDK-09 | 색·알파 블렌드 계수 | 고정 D3D12 preset의 대상 알파 계수는 0 | P5-03은 추가 색 대상과 resolve를 사용한다. 이후 실제 UI 합성 비용을 측정해 독립 블렌드 계수와 중간 포맷 필요성을 판단한다. |

요구는 별도 프로젝트에 자동 반영하지 않는다. 실제 bottleneck/기능 gap 근거와 재현 코드를 먼저 확보한다.
