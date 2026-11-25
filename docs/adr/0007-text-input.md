# ADR 0007 — 텍스트·IME·플랫폼 입력

상태 **P4-04 Core 논리 입력 · P6-03 TextInput 확정 입력 적용 · P7-01 텍스트 경계 확정 · P7-02 단일 행 편집 연결 · P7-03 Win32 IMM32 자동 검증**. 결정일 **2026-11-24**. 플랫폼 IME·고급 편집·접근성 수용은 P7에서 추적한다. [입력 API](../CORE_API.md#input-dispatcher) · [TextInput 계약](../CORE_API.md#controls)

## 결정

- 플랫폼 호스트가 OS 창·이벤트 루프와 포커스·캡처·DPI·IME·접근성 제공자를 소유한다. 호스트는 포인터·키·터치·포커스·캡처 이벤트를 논리 좌표와 대상을 가진 typed 입력으로 변환해 UI 소유 스레드에 전달한다. 포인터 캡처를 잃으면 해당 제스처를 취소한다. Core는 창과 대상의 세대를 확인한 뒤 입력을 적용한다.
- Core의 텍스트는 검증된 UTF-8로 유지하고 Windows 호스트에서 네이티브 UTF-16 경계를 처리한다. 합성 문자열과 범위·선택, 후보창에 전달할 캐럿 위치는 입력 세션에 둔다. 유효한 확정 입력만 상태 트랜잭션으로 반영한다. 포커스 상실·노드 교체·창 닫기 뒤 도착한 이전 세대의 확정 입력은 거부한다.
- 글꼴 서비스에 글꼴·크기·스케일·방향·언어·fallback 환경을 전달한다. 배치와 그리기는 같은 텍스트 run의 줄 경계·baseline·글리프 위치를 사용한다. 논리 캐럿과 선택 끝점은 Core의 Unicode 17 확장 그래핌을 따른다. 화면 좌표는 글꼴 배치의 클러스터와 원문 바이트 범위를 연결한다. 플랫폼 글꼴 서비스의 래스터 결과를 어댑터가 글리프 atlas에 올리고 제출 펜스까지 보유한다. 캐시는 글꼴·환경·배치 제약처럼 결과에 영향을 주는 입력이 바뀌면 무효화한다.
- Core는 role·name·value·state·action·bounds를 포함하는 불변 접근성 스냅샷을 발행한다. 호스트가 이를 네이티브 제공자로 연결한다. 액션은 UI 스레드의 typed 명령으로 요청하고 대상 세대와 활성 여부를 확인한다.

직접 OS 메시지를 Core에 전달하는 구성과 공통 호스트 계약을 비교했다. 공통 계약은 입력 재현과 이전 세대 거부를 테스트할 수 있고 각 플랫폼에서 문자 인덱스·좌표·이벤트 순서를 변환하고 검증하는 비용이 든다.

P6-03의 TextInput은 포커스 세션에 연결된 전체 문자열을 검증한다. Win32 Settings의 기본 문자 입력은 UTF-16 쌍을 UTF-8로 변환하고 같은 세션에서 받은 값만 상태에 반영한다. 숨긴 창의 시험에서 완성된 쌍과 포커스 변경 뒤 이어진 이전 쌍을 검증했다. [P6-03 실행 원자료](../benchmarks/results/phase6/2026-11-25/core-value-controls-01/summary.json)

P7-01에서 Unicode 17 공식 766개와 DirectWrite 클러스터·대체 글꼴 9개 사례를 검증했다. HarfBuzz·FreeType은 격리 후보로 확인했고 Windows에는 DirectWrite를 유지한다. [텍스트 처리 기준](../TEXT_PIPELINE.md)

P7-02는 Core의 단일 행 편집과 Win32 Settings의 선택·캐럿, UTF-16 클립보드 호스트를 연결했다. Core는 그래핌 범위와 포커스 세션을 검증한 뒤 변경을 호스트에 게시하고, 실패 시 기록과 선택을 보존한다. [편집 API](../CORE_API.md#text-editing)

P7-03에서 Settings의 IMM32 조합 메시지와 후보창 배치를 연결했다. 조합 상태는 포커스 세션과 시작 선택에 연결되고 미리보기는 화면에서만 갱신된다. 숨긴 창 메시지와 화면 밖 검증을 통과했고 실제 IME 후보창 관찰이 남았다. [Windows IME](../WINDOWS_IME.md)

## 근거와 잠정 항목

Windows 검증 경로로 Win32·IMM32·UI Automation과 DirectWrite를 사용한다. 격리 데스크톱에서 User32 포커스·캡처, 주입한 IME 메시지·UTF-16 경계, 별도 UI Automation 클라이언트의 조회와 만료 제공자 거부를 검증했다. DirectWrite 실험의 확인 범위는 영문·한글 intrinsic 크기·baseline과 D3D12 글리프 출력이다. [입력 실험](../research/PLATFORM_INPUT_REPORT.md) · [DirectWrite 레이아웃](../research/FLEX_LAYOUT_REPORT.md) · [P3-06 재검증](../research/PHASE3_PLATFORM_TOOLING_ADRS.md)

제품 Windows 텍스트 입력 브리지는 잠정이다. 실제 한국어 IME 후보창·TSF, 복합 문자·양방향 조판·fallback, 스크린 리더의 알림과 액션, DPI 변경·다중 창·모니터를 실기에서 확인한다. Linux와 macOS의 입력·글꼴·접근성 구현 선택은 각 OS에서 조합 확정·취소, 캐럿 위치, 접근성 액션이 같은 호스트 계약을 만족할 때 확정한다.

## 재검토 조건

P3-07 Settings에서 두 작성 경로의 텍스트 확정·취소·포커스 상실·이전 대상 거부를 동일한 입력으로 확인한다. 고유 OS의 캐럿, 포커스 또는 접근성 액션 정보를 현재 경계가 보존하지 못하면 공통 입력 계약을 재검토한다. 실제 OS·보조기기 수용은 P7-01~06의 근거에 연결한다. [선택 API 확인 과제](README.md#선택-api-확인-과제)
