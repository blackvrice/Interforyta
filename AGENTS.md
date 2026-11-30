# GraphicsUI 공통 AI 개발 지침

이 지침은 AI 도구·모델(Codex, Claude, Gemini 등)과 사람 개발자 모두에게 적용한다.
최신 사용자 명시 요청 및 상위 실행 정책을 우선하고 작업 경로의 더 구체적인 지침을 확인한다.
채팅 이력이 아닌 **저장소의 상태·검증 증거**를 기준으로 이어서 개발한다.

## 1. 프로젝트 경계

- GraphicsUI: `D:\source\GraphicsUI`, 원격 `https://github.com/blackvrice/GraphicsUI.git`, 기본 개발 브랜치 `main`.
- GraphicsSDK: `D:\source\GraphicsSDK`, 원격 `https://github.com/blackvrice/GraphicsSDK.git`.
  SDK 수정이 필요한 경우 해당 저장소의 `AGENTS.md`를 먼저 읽는다. GraphicsUI 작업에서 SDK를 임의로 수정하거나 두 저장소의 변경을 섞지 않는다.
- C++23/CMake, namespace `graphics_ui`, package `GraphicsUI`, 핵심 target `GraphicsUI::Core`를 유지한다. 현재 개발 snapshot은 `0.0.1`이며 버전의 정본은 CMake다.
- Core는 OS·GPU·외부 UI 라이브러리와 독립적이다. OS native Host, SDK renderer(`GraphicsUI::SdkRenderer`), IDE/Designer 및 제품 예제는 명시된 계층 경계를 지킨다.
  공개 Core 타입·설치 export에 Win32, X11, AppKit, D3D12, Vulkan, Metal 또는 경쟁 프레임워크 타입·의존성을 노출하지 않는다.
- SDK 기본 SNAPSHOT pin, 선택 EXTERNAL provider 계약, [의존성 lock](dependencies.lock.json)과 [라이선스 고지](THIRD_PARTY_NOTICES.md)를 보존한다.
  revision 변경·외부 코드 도입은 별도 평가와 승인된 범위의 작업이다. 경쟁 구현·연구 후보는 격리하고 `GUI_BUILD_*` 기본 OFF 정책을 지킨다.
- 다른 프로젝트(예: Sandbox)를 참고할 때는 읽기 전용이다. 해당 프로젝트에 수정·커밋·PR을 만들거나 강제로 통합하지 않는다.

## 2. 작업 시작과 작업 ID 선택

1. `git status --short --branch`, `git log -5 --oneline`, 원격 URL을 확인한다. 기존 로컬 수정 및 staged/untracked 파일의 소유 범위를 구별한다.
2. [현재 대시보드](docs/DEVELOPMENT_STATUS.md), [인수인계](docs/AI_HANDOFF.md)의 최신 관련 항목, [상태 정본](docs/DEVELOPMENT_TASKS.json)에서 지정 ID의 선행 조건·scope·acceptance·tests·evidence·blocked_conditions를 확인한다.
3. 사용자가 ID를 지정하면 그 ID부터 진행한다. 단순히 “다음 개발”이라고 하면 실제 진행중인 ID를 먼저 이어받고, 없으면 `python tools/development_roadmap.py --next`와 focus를 확인한다. 선행 충족과 실제 장비/권한 가용성은 별개다.
4. 환경 차단이나 다른 AI의 진행중 변경과 충돌하면 임의로 완료 처리·우회하지 않는다. 독립 작업이 가능하면 이유와 범위를 알리고 선택한다. 부분 작업을 분리할 경우 독립된 ID·선행 조건·완료 기준을 명시하고 원래 미충족 요건을 보존한다.
5. 해당 ID에 필요한 코드·테스트·문서를 검색하여 실제 동작 경로를 완성한다. 계획만 제출하지 말고 구현 → 검증 → 기록 → Git 반영까지 진행한다. 전체 프로젝트를 무관한 방향으로 재설계하지 않는다.

## 3. 공통 코딩 및 설계 규칙

- 인접 코드의 명명/들여쓰기/include 방식을 따른다. C++ 공개 타입은 PascalCase, 함수는 camelCase, Python은 snake_case가 기본이며 기존 필드 명명은 보존한다.
- 명확한 책임·단위·수명 표현을 우선한다. 무관한 재포맷, 불필요한 래퍼/추상 계층·전역 상태·죽은 코드 추가를 금지한다. 중복 제거가 실제 개선일 때만 helper를 추가한다.
- 실패는 기존 `graphics_ui::core::Result<T>` / `ErrorCode` 등 해당 계층의 오류 계약으로 전달한다. 예외/오류를 성공·빈 값으로 숨기지 않는다. 미지원 경로는 명시적으로 구분한다.
- RAII, 명시적 소유권, owner thread, revision/generation/token 검증을 유지한다. 입력·범위·세대·상태 검증 후 변경하고, 거부·부분 실패·OOM·재시도에서 이전 유효 상태와 수명을 보존한다.
- GPU 자원은 실제 완료 fence와 소유권 계약을 지킨다. 외부 장치/queue/surface/image를 UI가 불법으로 소유·재생성하지 않으며, native 자원 격리와 복구 계약을 유지한다.
- TextDocument/TextInput의 UTF-8 바이트·Unicode scalar/grapheme·UTF-16·line/visual cluster 위치를 혼동하지 않는다. 편집 전 경계, version, undo/redo 및 snapshot 불변성을 검증한다.
- hot path의 할당·복사·대기·동기화를 근거 없이 늘리지 않는다. 성능 개선/자료구조 채택은 같은 정확성 oracle과 동일 조건의 전후 측정에 근거한다. 큰 구조와 새 의존성은 실험·회귀·설치 검증 뒤에 채택한다.
- 사용자의 기존 데이터·UI 디자인·라이선스와 저작권을 존중한다.

## 4. 검증 및 벤치마크 완료 기준

- 변경에 직접 관련된 기존 테스트부터 실행한다. 회귀 경계 검증이 필요하면 실패를 검출할 의미 있는 새 테스트를 추가한다. 문서 전용 변경에 새 코드 테스트를 억지로 만들지 않는다.
- 구현 범위에 맞게 Release/CTest, 부정 입력/수명/rollback, ASan·UBSan 등 가용한 sanitizer를 확인한다. 공개 API/패키지 변경은 관련 native backend 및 설치 `find_package(GraphicsUI)` 소비자와 Core 독립성까지 확인한다.
- CPU/mock/headless/software GPU/실제 물리 GPU/실제 native desktop/실제 시스템 IME/외부 프로토콜 fixture/CI 결과를 구분한다. 빌드 성공·주입 fixture를 실기 수용으로 바꾸지 않는다.
- 벤치마크는 정해진 seed·데이터·trace·warmup·반복·backend·adapter·driver·compiler·optimization·validation·resource reuse 조건을 맞춘다. P50/P95/P99, memory 종류, CPU/GPU timestamp 및 실제 정확성 결과를 분리한다. 미측정은 null 또는 미실행으로 기록한다.
- 기존 기준을 낮추거나 테스트/실패 샘플을 삭제하여 통과를 만들지 않는다. 원래 실패와 원인을 보존하고, 변경된 조건으로 한 후속 실행은 별도 결과로 구분한다.
- 기존 증거·raw log·receipt·source archive의 바이트 및 해시를 변경하지 않는다. 새 실행은 `out/<task>-<run>` 등 새 출력 디렉터리, 결과는 `benchmarks/results/phaseXX/YYYY-MM-DD/<run>/`의 별도 evidence에 기록한다.
- 보고서/manifest에는 task ID, 실제 명령, test count, 결과/실패/미실행, 환경·compiler/SDK revision, 소스/원자료 identity, 재현 경로와 한계를 명시한다. 과거 성공을 현재 소스의 결과로 재귀속하지 않는다.

## 5. 로드맵 상태와 인수인계

상태의 유일한 원본은 [DEVELOPMENT_TASKS.json](docs/DEVELOPMENT_TASKS.json)이다.
자동 생성된 `DEVELOPMENT_STATUS.md`, `EXTENSION_ROADMAP.md`, `ROADMAP_STATUS.md`의 생성 영역을 직접 수정하지 않는다.

- `planned`: 미진행. 선행 및 환경 조건을 상세히 기록한다.
- `active`: 실제로 작업중인 ID. `active_task`는 실제 active expansion task 하나와 정확히 일치하고 `focus`를 그 ID로 맞춘다.
- `done`: 해당 ID의 모든 완료 기준을 실제 검증했다. evidence·status_detail에 구체적 결과를 남긴다.
- `blocked`: 외부 조건/선행 작업 때문에 완료 불가. `blocked_conditions`에 원인과 필요한 증거/환경을 명시한다.
- `qa_pending`: 구현 후 정해진 QA가 남아 있음. 미검증과 완료를 구분한다.

상태 변경 시 `as_of`를 현재 작업일로 갱신하고 `status_detail`에 구현 완료 범위, 실제 검증, 왜 아직 완료가 아닌지(해당 시), 다음 작업을 적는다.
사용자가 명시적으로 직접 실기 통과를 확인한 것은 사용자 확인으로 구분해 기록한다.
실제 작업 종료 후 `active_task`를 비우고 적절한 다음 `focus`를 지정한다. 다른 AI가 계속 수행 중이면 활동 기록을 지우지 않는다.

```sh
python tools/development_roadmap.py --write
python tools/development_roadmap.py --check
python tests/test_development_roadmap.py
python tools/development_roadmap.py --next
```

완료/중단 때 [AI_HANDOFF.md](docs/AI_HANDOFF.md)에 짧은 최신 항목을 남긴다: ID/구현 범위, 변경 파일 또는 문서 링크, 실행한 검증과 미실행/차단 원인, commit/push 여부, 바로 이어서 할 작업.
확정된 역사적 증거를 덮어쓰지 말고, 중단 시 실제 미완료 상태를 유지한다.

## 6. 멀티 AI·환경·Git

- 다른 AI가 변경한 worktree/index를 사용자 작업으로 간주한다. 시작/스테이지 직전에 상태를 확인하고 동일 파일/로드맵을 동시에 수정하지 않는다. 충돌 가능성이 있으면 읽기 또는 독립 파일 작업까지만 하고 소유 범위를 확인한다.
- `git add .`, 무차별 reset/restore/clean/stash, 기존 변경 되돌리기·이력 재작성·강제 푸시 금지. 외부 staged 파일을 자신의 커밋에 넣거나 임의 unstage하지 않는다.
- 검증 후 이번에 변경한 파일만 명시적으로 stage, `git diff --cached --check` 및 staged 목록 확인, 짧은 의미 있는 commit message. 기존 사용자 요청 범위에서 `main`에 push하고 local HEAD와 원격 SHA 일치를 확인한다.
- 다른 AI의 커밋/원격 변경이 있으면 먼저 상태/충돌을 확인한다. dirty worktree에 무조건 pull/rebase하지 않는다. CI 결제·한도·runner 부족 등 시작 전 차단은 코드 실패와 구분한다.
- 사용자 PC 사용 중에는 전경 창 조작을 하지 않는다. 가능한 검증은 숨김 HWND·offscreen·private Xvfb 등 격리 환경에서 실행한다. 실제 화면/물리 장치가 필수라면 사용자와 실행 조건을 확인한다.
- GPU runner는 저장소의 직렬 실행 정책을 따른다. 독립 읽기/검사만 안전하게 병렬 처리한다. 시스템 드라이버·보안 정책·시스템 패키지 변경 또는 권한 확대는 별도 승인 범위를 확인한다.
- 토큰·비밀번호·개인정보를 소스/로그에 넣지 않는다. Windows 파일 작업은 PowerShell `-LiteralPath`와 명시 경로를 사용하고 재귀 삭제/이동 전 절대 경로 및 작업 영역을 확인한다.

## 7. 토큰 절약 및 결과 보고

- 긴 채팅·전 로드맵을 매번 재독하지 말고 위 정본에서 현재 ID, 최근 인수인계, 관련 소스와 증거만 확인한다. 검색은 `rg` 등으로 좁히고 불필요한 전체 로그 출력·반복 설명·무관한 테스트/재작성은 피한다.
- 토큰/시간이 부족하면 진행한 변경을 검증 가능한 작은 경계에서 정리하고, 미완료를 완료로 표시하지 않는다. 짧은 인수인계로 다른 AI가 중복 구현/측정 없이 다음 정확한 명령부터 재개할 수 있게 한다.
- 결과는 한국어로 간결하게 보고한다: **완료 ID · 구현 효과 · 실제 검증 결과 · 남은/차단 조건 · 전체/Phase 진행률 · commit/push 상태 · 다음 ID**. 추정과 측정, 로컬과 원격, 실제와 fixture를 명확히 구분한다.
