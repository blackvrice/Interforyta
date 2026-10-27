# 공정성 및 계측 계획

구현군: AI-assisted exploratory. 사람이 작업한 연구와 합치지 않는다. 모델은 이 세션에서
시스템이 명시한 GPT-6 기반 Codex이며 정확한 배포 build ID/파라미터는 미제공(null).
입력 요구사항은 보존한 PROJECT_BRIEF와 사용자 저장 경로/GitHub 지시다.
도구는 local PowerShell/MSVC/CMake/Python, 공식 문서 웹 읽기, GitHub이다.
모델의 사전 학습 편향과 프레임워크별 생성 코드 완성도 차이가 있다. 생산성 승자를 단정하지 않는다.

장비는 runner가 환경 receipt에 기록한다. Windows에서 측정하며 Linux/macOS 런타임은
현 장비에서 미검증이다. compiler/build configuration은 각 빌드 로그와 연결한다.
첫 환경 설치, 학습, 최초 구현, 실패 수정, 후속 변경, 최종 빌드를 분리한다.
이 연구 세션의 전체 경과 시간을 TFC로 제시하지 않는다.

순서 편향 통제 계획: 첫 회 Qt→Slint→ImGui→RmlUi, 두 번째 역순, 세 번째 순환.
현재 단일 에이전트 탐색 실행은 counterbalanced human study가 아니다.
학습 시간과 개발자 경력은 미확보이며 평가군 metadata에서 null 처리한다.

외부 플러그인 기본 금지. 공식 backend/FreeType처럼 실행 필수인 항목은 의존성표에 명시한다.
docking 등 외부 보완은 별도 variant. 공통 fixture가 바뀌면 schema/fixture version 증가 및 전체 재측정.
기능 완료 독립 검증자는 현재 미배정. 자동 검사 + screenshot 관찰은 연구자 독립 평가를 대체하지 않는다.

raw 결과는 덮어쓰기보다 새 run directory로 저장한다. source hash, dirty 상태와 exit code를 남긴다.
warmup은 통계에서 제외한다. correctness 실패는 timing 비교에서 제외하고 사유 보존.
draw-call count는 recording counter와 실제 backend 제출을 구분한다.
폰트, scaling, native backend, VSYNC가 동등하지 않은 경우 탐색 그룹을 나눈다.
