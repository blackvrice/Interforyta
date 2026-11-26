# GraphicsUI 컴파일러·IR·개발 도구

## 현재 아키텍처와 호환성

P0~P3 결과를 기준으로 typed C++ Builder, retained 컴포넌트, 단일 UI 소유 스레드, measure/arrange, 불변 display list, SDK 독립 어댑터를 유지한다. P3-07은 C++/XML 세 화면의 136프레임과 화면 밖 Viewport를 대조했고 P3-09는 두 Editor 경로의 롤백·재진입·종료를 Release와 ASan으로 확인했다. GXML의 새 이름공간과 GCSS의 제한 규칙은 이 경계에 연결한다. P3의 평가에는 독립 작성자·실제 표시·통합 비용이 결측이다. **G2 CONDITIONAL · G3 BLOCKED** 판정이 적용된다. [이전 평가](research/PHASE3_EVIDENCE_ASSESSMENT.md) · [선택 API](research/PHASE3_SELECTED_API.md) · [통합 수명](research/PHASE3_INTEGRATED_LIFETIME.md) · [기준선](PHASE3_DESIGN_BASELINE_DRAFT.md)

GraphicsSDK 공개 Surface·Device·Queue와 작업 스레드 제약을 어댑터가 관리한다. 현재 작업용 SDK에는 MetalLayer 공개 계약이 있으나 GraphicsUI의 고정 입력과 실제 UI 확인 범위는 [고정 SDK 기록](GRAPHICSSDK_COMPATIBILITY.md)에 따른다. 언어 컴파일러와 도구는 SDK 없이 빌드하며 공개 UI API나 SDK pin은 이번 변경의 대상이 아니다. Linux Vulkan·macOS Metal 제품 UI는 별도 검증이 필요하다.

## 컴파일 파이프라인과 IR

```mermaid
flowchart LR
    GXML["GXML · Expat"] --> S["스키마 · 바인딩 · 명령 검사"]
    GCSS["GCSS · 제한 규칙"] --> S
    CPP["Typed C++ Builder"] --> S
    S --> IR["공통 검증 문서와 원본 매핑"]
    IR --> DEV["개발용 Preview"]
    IR --> AOT["AOT 최적화 · C++ / 데이터 후보"]
    DEV --> CORE["UI 상태 · 배치 · 렌더 기록"]
    AOT --> CORE
```

스키마 레지스트리는 요소·속성·자식 슬롯·기본값과 스타일·명령 타입을 제공한다. 제품 IR은 포맷·스키마 버전과 문서 ID, 안정 노드 키·등록 타입과 순서가 있는 슬롯, 정규화된 속성·스타일·리소스 참조, 바인딩 타입과 명령 ID를 담는다. 위치 정보는 소유 파일·범위·개정을 가리킨다. 디스크로 내보낼 때 명시적인 포맷 버전과 콘텐츠 해시를 검증하고, CLI·Designer·LSP가 같은 의미 및 지원 레지스트리를 사용한다.

0.1.0은 GXML을 파싱해 타입·이름·입력 크기를 1차 검사한 뒤 기존 `layout.gui`의 Program과 C++ 검사기로 내린다. GCSS의 정적 크기·색상은 그 과정에서 해석한다. 기존 생성기는 스키마·명령을 검증해 `layout.generated.hpp`와 프레임 함수·메타데이터를 만든다. `layout.map.json`에는 원본과 산출물 SHA-256, 중간 줄과 네이티브 줄의 GXML/GCSS 출처가 있다. 원본은 현재 줄 단위로 제공한다. 산출물은 임시 폴더에서 검증 후 파일 단위로 교체하고 맵을 마지막에 게시한다. 소비 도구는 맵과 산출물의 해시를 대조한다. 이 실험 IR은 교환용 제품 포맷을 확정하기 위한 비교 입력이다.

P4-08의 `gxmlc.py --validate`는 공유 레지스트리에서 0.2 타입, 속성, 슬롯과 중첩 경계를 검사한다. 로컬 컴포넌트, 리소스와 호스트 필드의 참조 그래프 및 이벤트 계약을 검증하며, CLI `--describe-schema`가 같은 등록 정보를 JSON으로 제공한다. [등록 문법과 실행](GXML_SCHEMA.md)

P4-09의 `gxmlc.py --compile-core`는 검증한 템플릿을 펼쳐 C++에서 직접 작성할 수 있는 `Document`를 생성한다. 같은 Core 세션으로 상태와 명령을 연결하고 GCSS 특이도·상속 및 실제 컨트롤 상태를 적용한다. [공통 문서와 입력 실행](GXML_CORE_DOCUMENT.md)

P5-08의 `gxmlc.py --compile-ir`는 같은 공통 문서를 버전형 `.guir`로 내보낸다. 설치 Core의 `loadDocumentIr()`가 해시·타입·참조·원본 범위를 검사하고, 결과를 같은 `DocumentSession`에 전달할 수 있다. [저장 포맷과 검증 로더](GXML_DOCUMENT_IR.md)

## AOT 출력 후보와 측정 계획

| 후보 | 장점과 비용 | 현재 근거 |
|---|---|---|
| C++ 생성 | 생성 문서를 실행 파일에 포함한다. UI를 변경하면 필요한 번역 단위와 실행 파일을 다시 빌드한다. | P5-09의 10개·500개 노드 비교 및 C++ 증분 기록 |
| Binary UI | 버전형 `.guir`로 외부 문서를 배포하고 검증 로더로 구성한다. | P5-08 공통 IR, P5-09 로드·크기·증분 비교 |
| Bytecode | 문자열을 공유하고 `.guib` 문서 명령을 실행한다. | P5-09 opcode·문자열 경계 및 실행 비용 검증 |
| Hybrid | C++ 토폴로지와 `.guih`의 스타일·바인딩·리소스를 배포한다. | P5-09 지문 검증 및 스타일 변경 시 데이터 재생성 |

P5-09는 동일 문서와 상태 전이의 7개 Mock 프레임을 네 후보에서 대조했다. C++ 호스트와 설치 Core를 고정하고 빌드·문서 구성·마운트·입력/렌더·프로세스 메모리를 기록했다. [배포 후보 포맷과 결과](GXML_AOT_DEPLOYMENT.md)

제품 부하 비교에서는 1,000·10,000 요소와 100,000+ 가상 행, Grid/Dock·다중 창·차트·동시 애니메이션·DPI·게임 HUD와 월드 UI를 다룬다. 시작과 UI 로드, RAM/VRAM·유휴/작업 CPU·GPU, frame P50/P95/P99·FPS·1% low, layout/style/binding/input→표시·draw call, 전체/증분 빌드·바이너리·Hot Reload 경과를 분리한다. WPF·WinUI 3·Qt Widgets/Quick·Avalonia·Flutter Desktop·Electron·Dear ImGui·Unity UI Toolkit과 기존 C++ Builder에 동일 시나리오를 맞춘다. [초기 실험](research/GXML_PHASE3_REPORT.md)

현재 생성 C++도 동적 값은 기존 환경의 이름 기반 조회로 읽는다. 후속 AOT에서는 정적 트리·스타일/선택자 인덱스·ID 할당·문자열과 스타일 중복 제거·상수 계산·리소스 그래프 정리·정적 바인딩·이벤트 연결·데이터 정렬/압축을 실험한다. 결정론적 생성과 소스 맵을 기준으로 콘텐츠 키·증분·독립 소스 병렬화를 평가한다. 동적 데이터·창 크기·테마·애니메이션·조건/반복은 런타임에 남는다.

## Runtime과 스레드

개발 경로는 검증된 레코드와 상세 진단을 Preview에 발행한다. 배포 기본은 사전 컴파일된 문서와 리소스이며, 안전 검증은 유지한다. Hot Reload·Inspector·디버그 정보·Profiler는 실행 구성에서 선택한다. 변경 시 안정 키·타입·상태 버전이 일치하는 범위에서 상태·포커스·스크롤·입력을 보존한다. 실패 후보나 오래된 개정은 현재 스냅샷을 변경하지 않는다.

문서 파싱·컴파일, 리소스 로드·디코딩, 글꼴 준비는 독립 작업 후보이며 값과 불변 결과를 UI 소유 스레드에 전달한다. 레이아웃·애니메이션·렌더 기록의 병렬화는 독립성 및 실제 비용을 확인한 뒤 선택한다. GPU 제출과 자원은 생성 스레드·펜스·세대에 귀속한다. 전체 배치·재생을 참조로 유지하고 dirty/incremental layout/style, 배치·캐시·atlas, culling·virtualization·pool·SIMD·스케줄러는 정확성·CPU/GPU/메모리 비교 뒤 채택한다. [소유권·오류·스레드 기준선](PHASE3_DESIGN_BASELINE_DRAFT.md#메모리소유권과-스레드이벤트)

## Designer와 LSP

편집기의 원본과 주석·토큰 범위를 보존하는 소스 모델, 변경 트랜잭션을 받는 편집 문서, 의미 검사용 AST·IR, 미리보기를 실행하는 런타임을 구분한다. Visual Canvas·Toolbox·Hierarchy, Property/Style Inspector, 리소스 탐색, GXML/GCSS 편집기와 Live Preview를 먼저 연결한다. 편집은 안정 키와 `expected_revision`으로 최소 소스 범위만 수정하고 Undo/Redo가 같은 패치를 사용한다. 소스 오류는 위치를 표시하며 마지막 유효 Preview를 유지한다. Drag & Drop·다중 선택·정렬/snap, 컴포넌트/바인딩/애니메이션/테마 편집, 멀티윈도우·반응형·플랫폼 Preview, Runtime Inspector·Profiler는 이후 단계다. WPF Designer·Qt Designer·Unity UI Builder·UMG·Godot·Figma·Roblox Studio·Android Layout Editor·Sandbox Studio에서 동일 편집 과제를 비교할 계획이다. [기존 Designer 계약](PHASE3_DESIGN_BASELINE_DRAFT.md#designer-모델과-편집-계약)

P8-07 LSP는 편집기 개정과 관련 파일을 공유 컴파일러에 전달한다. 등록 스키마 자동완성, hover, 정의 이동, UTF-16 진단, 현재 IR의 지문과 원본 범위를 제공한다. VS Code에서 저장 전 편집과 외부 모델 감시를 검증했다. [언어 서비스와 VS Code](GXML_LANGUAGE_SERVICE.md)

P8-08 Designer는 같은 편집기 버퍼에서 생성한 IR을 Core Preview로 실행한다. Canvas·Hierarchy와 GXML·GCSS Inspector를 연결하고 개정과 원본 버퍼를 검사한 범위 패치를 적용한다. 잘못된 편집과 렌더러 실패에서 마지막 정상 프레임을 유지한다. [Designer 실행과 검증](GXML_DESIGNER.md)

참조·rename, 포맷, quick fix와 다른 편집기 연동은 후속 도구 범위다. rename은 스코프를 확인한 문서 편집과 충돌 검사를 함께 적용한다. Designer는 같은 IR의 개정과 원본 위치를 사용한다.

## 리소스와 보안

문서는 등록 타입·명령·권한이 부여된 리소스 ID를 선언한다. 소비자는 사용자 업로드를 신뢰 경계 밖에서 검증하고 컴파일 입력 제한·포맷 해시·노드/깊이·셰이더/메모리/실행 비용 한도를 적용한다. 파일·네트워크·시스템 API는 마크업에 직접 연결하지 않는다. 신뢰하지 않는 UI의 명령이나 셰이더는 허용 레지스트리와 소비자 권한에서 확인한다. 제품 학습 자료에는 도구가 받은 파일 경로, 정규화한 패키지 ID, 로딩 오류와 원본 위치를 포함한다. 외부 DTD·처리 명령 차단 및 이름·타입 진단은 0.1.0에서 확인했고 실제 사용자 패키지 로더와 임의 셰이더 실행은 후속이다.

## Sandbox 연동과 배포

Sandbox는 읽기 전용 참고다. Studio의 UI 문서 서비스와 편집 패널, Game UI Designer와 런타임 capability·onAction 경계를 참조한다. GraphicsUI가 Sandbox 스크립트/ECS를 링크하지 않도록 독립 소비자 어댑터가 UI 명령·게임 상태·리소스·게임패드/터치·HUD/인벤토리 입력을 변환한다. 별도 데모가 화면/월드 UI, 런타임 동적 생성·사용자 UI 패키지 및 원본 왕복을 확인한다. ASTELUN·미디어 앱·일반 데스크톱 역시 같은 공개 문서와 선택형 모듈을 소비한다. [Sandbox Studio v0.10의 작업·검증 경계](https://github.com/blackvrice/Sandbox/blob/master/docs/roadmap/versions/v0.10.md)

Windows EXE·Linux ELF·macOS Mach-O/APP Bundle에 native UI를 연결할 계획이다. 정적/동적 링크, 리소스 임베드/외부 패키지, 단일 실행 파일의 OS 의존성을 설치 소비자로 확인한다. Windows D3D12·Linux Vulkan·macOS Metal 실제 GPU 출시는 해당 호스트 검증을 거친다. 고정 SDK 교체는 공개 API 차이와 설치 소비자 회귀를 수반한다. [GraphicsSDK 호환 정책](GRAPHICSSDK_COMPATIBILITY.md)

## 개발·마이그레이션과 버전

기존 Builder·`.gui`·XML/CSS 연구 예제를 계속 빌드할 수 있다. 새로운 언어를 시도하려면 기존 상태·명령 구현을 유지하고 우선 Window의 표시 상자·입력·버튼을 GXML로 옮긴다. 스타일은 GCSS 단순 규칙부터 매핑하고, 이름·타입 진단과 프레임 기록을 이전 화면과 대조한다. 큰 문서의 자동 변환과 호환 정책은 새 스키마 버전의 납품 과제다. [마크업·스타일 예제](../prototypes/gxml/settings.gxml) · [로컬 빌드](research/GXML_PHASE3_REPORT.md#재현)

Settings 생성 경로의 언어 버전은 `0.1.0-preview`, 산출물 매핑 포맷은 `1`이다. 등록 검증은 `0.2-schema-preview`를 보고하고 CMake 패키지는 `0.0.1`을 유지한다. 다음 단계는 공통 문서와 GCSS Core 실행이다. [기존 Phase와 버전 대응](ROADMAP.md#p3-언어-보완과-후속-구현)
