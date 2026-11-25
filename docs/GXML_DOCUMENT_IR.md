# P5-08 제품 문서 IR과 검증 로더

`gxmlc.py --compile-ir`는 GXML·GCSS를 검증하고 템플릿을 펼친 뒤 버전형 `.guir` 파일을 만든다. 기존 `--compile-core`와 같은 정규화 문서에서 노드 순서, 한정 ID, 바인딩, 리소스, 선택자와 스타일을 가져온다. 출력은 같은 입력에서 결정적이며, 생성 오류나 무변경 빌드에서는 이전 파일과 수정 시각을 보존한다.

같은 레코드를 사용하는 Bytecode와 Hybrid의 추가 파일 계약과 비용은 P5-09에서 확인했다. [AOT·배포 후보](GXML_AOT_DEPLOYMENT.md)

```powershell
python tools/gxmlc.py --compile-ir --markup prototypes/gxml/core-settings.gxml --style prototypes/gxml/core-settings.gcss --model prototypes/gxml/registered.model.json --output out/settings.guir
cmake -S . -B out/document-ir -DGUI_BUILD_GXML_STUDY=ON -DBUILD_TESTING=ON
cmake --build out/document-ir --config Release --target gui_gxml_study gui_gxml_core_document
ctest --test-dir out/document-ir -C Release -R '^gxml_(compiler|core_document|ir)_contracts$' --no-tests=error --output-on-failure
```

설치된 `GraphicsUI::Core`의 `<graphics-ui/core/document_ir.hpp>`를 포함하고 `loadDocumentIr(bytes)`에 파일 바이트를 전달한다. 성공 결과의 `document`를 `DocumentSession::create(std::move(ir.document), setup)`에 전달하면 실제 컨트롤을 만들고 등록한 호스트 필드와 명령을 연결한다. 로더 결과가 메모리를 소유하므로 로드 후 파일 버퍼를 해제할 수 있다. `setup`은 세션 생성 시 호출되며 포맷 검증은 호스트 코드 실행이나 파일 조회 없이 끝난다. [Core API](CORE_API.md#document-session)

## 파일 계약

리틀 엔디언 정수와 길이 접두 UTF-8 문자열을 사용한다. C++ 구조체 레이아웃과 포인터 값은 저장하지 않는다. 헤더는 48바이트다.

| 오프셋 | 형식 | 내용 |
|---|---|---|
| 0 | 8바이트 | `47 55 49 49 52 0d 0a 1a` |
| 8 | `u16` | 저장 포맷 버전 `1` |
| 10 | `u16` | 등록 스키마 버전 `2` |
| 12 | `u32` | 정확한 페이로드 바이트 수 |
| 16 | 32바이트 | 페이로드 SHA-256 |

페이로드의 레코드는 아래 순서로 배치한다. 문자열은 `u32` 바이트 수와 UTF-8 본문이다. 일반 레코드 수와 테이블 인덱스는 `u16`이며 선택 인덱스의 `ffff`는 생략을 뜻한다.

| 레코드 | 저장 규칙 |
|---|---|
| 프로필과 원본 | Core 프로필 `u8 0`, 원본 수 `u8`. 각 원본은 역할 `u8`(GXML, GCSS, 모델 순서), 파일명, `u32` 바이트 수, 32바이트 SHA-256을 담는다. GXML이 필수다. |
| 필드와 명령 | 이름순 레지스트리 두 개. 필드 타입 `u8`(텍스트, 불리언, 정수, 숫자 순서) 뒤의 의존 필드 수와 정렬된 인덱스 목록은 계산 필드를 나타낸다. 쓰기 가능한 필드의 수는 `ffff`다. 명령은 인수 타입 `u8`(`ff`면 인수 생략)과 쓰기 대상 인덱스를 담는다. |
| 리소스 | ID순으로 ID, 타입 `u8`(텍스트, 색상, 글꼴 순서), 원본 범위, 타입별 값을 담는다. 별칭은 동일 타입의 최종 값으로 정규화한다. 색상은 RGB 세 바이트, 글꼴 ID는 `u64`다. |
| 노드 | 부모가 먼저 오는 순서대로 ID, 부모 인덱스, 등록 타입 `u8`(Window, Panel, StackPanel, Grid, FlexPanel, TextBlock, TextBox, Button 순서), 클래스와 템플릿 ID 목록, 가로 배치 플래그와 열 수 각 `u8`, 인라인 스타일, 텍스트·활성 값, 명령 인덱스, 정의 범위와 펼친 `Use` 범위 목록을 담는다. 첫 Window의 ID가 문서 ID다. 텍스트는 `u8` 태그 0 리터럴, 1 필드, 2 리소스를 사용한다. 활성 값은 `u8` 태그 0 거짓, 1 참, 2 필드다. |
| 규칙 | 선언 순서대로 선택자 부분 수 `u8`와 각 부분의 선택 타입(`ff`면 생략), ID, 클래스 목록, 상태·루트·관계 각 `u8`, 스타일과 GCSS 원본 범위를 담는다. 상태는 없음·비활성·포커스·호버·눌림 순서, 관계는 없음·직계 자식·후손 순서다. |

스타일의 첫 바이트는 width, height, gap, font-size, padding, color, background-color, font-id 순서의 존재 비트다. 설정한 속성만 같은 순서로 저장한다. 길이는 논리 픽셀 `u16`, 여백은 왼쪽·위·오른쪽·아래 네 길이다. 색과 글꼴은 `u8` 태그 0 리터럴 또는 1 리소스 인덱스로 적는다. 작성 시 `var()`를 해석하며, 색·글꼴을 참조하는 `resource()`는 타입이 있는 리소스 참조로 남는다.

원본 범위는 해당 역할의 파일 내 `[begin, end)` 바이트 오프셋 두 개(`u32`)다. 전체 파일 지문에 BOM과 CRLF를 포함한다. 노드와 리소스는 여는 태그를, GCSS 규칙은 선택자 시작에서 닫는 중괄호까지를 가리킨다. 펼쳐진 노드는 정의와 바깥쪽부터 안쪽까지 사용 지점을 함께 담는다. 도구는 `matchesDocumentIrSource()`로 원본 개정을 확인한 뒤 범위를 적용한다.

로더는 전체 8 MiB, 원본당 64 KiB, 노드 512개·깊이 32·자식 128개, 레지스트리와 규칙 각 128개, 선택자 부분 8개 한도에서 읽는다. 버전과 크기, 페이로드 해시, UTF-8, 테이블 참조, 타입·선택·토폴로지·범위를 모두 검증하고 성공한 결과만 반환한다. 계산 필드의 순환은 `dependency_cycle`, 입력 한도 초과는 `limit_exceeded`, 지원 밖 버전과 잘못된 입력은 `invalid_argument`로 반환한다. 해시는 바이트 변경 감지에 사용하며 서명이나 권한 검증은 호출자의 배포 계약에 속한다. [SHA-256 규격](https://csrc.nist.gov/pubs/fips/180-4/upd1/final)

## 렌더 백엔드 연결

| 요청 | 0.3 후보의 동작 |
|---|---|
| Core GCSS와 등록 TextBox·Button 상태 | `DocumentSession`이 배치와 불변 DisplayList를 만든다. 같은 목록을 Mock 또는 애플리케이션이 선택한 SDK 어댑터에 전달한다. |
| GCSS Graphics shader·blur·backdrop·render-cache 등 | Core 등록 범위에서 제외된 속성이므로 생성 중 해당 선언의 `E_GCSS`를 반환한다. Core 로더는 미등록 프로필을 거부한다. |
| D3D12 기능과 fallback | 호스트가 SDK의 capability를 확인하고 명시적으로 `Fallback::mock`을 선택한다. 지원되지 않는 기능의 오류와 Mock 결과는 어댑터 계약을 따른다. |
| GPU 제출 자원 수명 | SDK 어댑터의 `submitFrame()`이 GPU 제출 자원을 펜스까지 보유한다. IR 로딩과 해제는 호스트·장치 세대 및 GPU 티켓 소유권과 독립적이다. |

Graphics 확장은 백엔드별 등록 기능·저하 정책·펜스 수명을 검증한 뒤 지원 범위를 늘린다. 이번 동등성 검증은 Core의 배치와 Mock 그리기 기록에서 수행했다. [SDK 렌더 어댑터](SDK_RENDERER.md#선택과-출력) · [GCSS 확장](GCSS_SPEC.md)

## 검증 결과

2026-11-26 Windows x64 MSVC Release에서 CTest 78개가 통과했다. 설치 Core의 독립 소비자 테스트 2개는 직접 작성 문서와 최소 `.guir` 파일을 각각 렌더링했다. RelWithDebInfo의 AddressSanitizer 구성은 Core 상태·입력·배치와 세 GXML 테스트 6개를 통과했다.

공통 Settings의 IR 로드, 생성 C++과 직접 작성한 C++ 세 경로에서 포커스·한글 편집·눌림·저장·폭 축소를 포함한 7개 프레임의 배치와 Mock 그리기 기록이 일치했다. BOM·CRLF·비ASCII 원본 및 중첩 템플릿 지점을 확인했다. 버전·해시·길이 오류와 해시를 다시 계산한 잘못된 타입·참조·범위를 거부했다. 이전 DSL 생성물과 P4-09 C++ 헤더의 지문도 일치했다. [검증 요약](../benchmarks/results/phase5/2026-11-26/gxml-document-ir-01/summary.json)

```powershell
cmake --install out/document-ir --config Release --component Core --prefix out/document-ir-install
cmake -S tests/core-consumer -B out/document-ir-consumer -DCMAKE_PREFIX_PATH="$PWD/out/document-ir-install" -DGUI_TEST_DOCUMENT_IR="$PWD/benchmarks/results/phase5/2026-11-26/gxml-document-ir-01/installed.guir"
cmake --build out/document-ir-consumer --config Release
ctest --test-dir out/document-ir-consumer -C Release --no-tests=error --output-on-failure
```
