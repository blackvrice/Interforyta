# P4-09 공통 문서와 GCSS Core 실행

GXML의 `--compile-core`와 C++ 작성 경로는 같은 `graphics_ui::core::Document`로 연결된다. `DocumentSession`이 `ComponentTree`를 마운트하고 Core의 상태·입력·배치·DisplayList를 사용한다. Settings 예제는 템플릿을 두 번 펼쳐 같은 계산 필드를 보여주고, 이름 편집과 Save를 등록 명령으로 연결한다. [GXML](../prototypes/gxml/core-settings.gxml) · [GCSS](../prototypes/gxml/core-settings.gcss) · [독립 C++ 작성 예제](../prototypes/gxml/core_document.cpp)

```powershell
python tools/gxmlc.py --compile-core --markup prototypes/gxml/core-settings.gxml --style prototypes/gxml/core-settings.gcss --model prototypes/gxml/registered.model.json --output out/core.generated.hpp
cmake -S . -B out/core-document -DGUI_BUILD_GXML_STUDY=ON
cmake --build out/core-document --config Release --target gui_gxml_study gui_gxml_core_document
ctest --test-dir out/core-document -C Release -R '^gxml_(compiler|core_document)_contracts$' --no-tests=error --output-on-failure
```

생성 헤더의 `graphics_ui::generated::document_settings()`를 `DocumentSession::create()`에 전달한다. 함수 이름은 `document_`에 루트 ID를 붙이며 ID의 하이픈은 밑줄로 바뀐다. 호스트가 `Setup`에서 세션 소유 `StateStore`의 필드와 시그니처가 맞는 명령을 등록한다. 문자열 변경 명령은 제안을 같은 필드에 게시하며, `Button` 클릭 명령은 인자를 받지 않는다. `render()`가 배치와 그리기 목록을 만들고, `pointer()`와 `key()`가 실제 Core 컨트롤로 이벤트를 전달한다. `editText()`는 활성 포커스 세션을 사용한다.

## 지원하는 문서와 스타일

`Window`, `Panel`, `StackPanel`, `Grid`, `FlexPanel`, `TextBlock`, `TextBox`, `Button`을 Core 흐름 배치로 실행한다. `Component`와 `Template`은 단일 루트를 선언하고 `Use`가 인스턴스를 만든다. 인스턴스 루트는 `Use`의 ID와 지정한 크기를 사용한다. 하위 ID에는 `summary/status`처럼 인스턴스 ID가 붙는다. 템플릿 원본 ID도 GCSS 선택에 사용할 수 있다. 등록 리소스의 문자열·RGB·글꼴 ID 및 동일 타입 별칭은 생성 단계에서 해석한다. 펼친 문서는 512개 노드와 깊이 32까지 허용한다.

GCSS는 타입·클래스·ID 복합 선택자, 자식·후손, `:root`, `:focus`, `:hover`, `:pressed`·`:active`, `:disabled`를 처리한다. ID 수, 클래스·상태·`:root` 수, 타입 수의 순서로 특이도를 비교하고 동점이면 나중에 선언한 속성이 적용된다. `color`와 글꼴이 상속되며 크기와 배경은 각 노드에서 결정한다. `:root`의 `--token`은 `var(--token)`으로 참조하고 `resource(id)`로 등록한 색상과 글꼴을 사용할 수 있다. 세션의 실제 포커스·누름·활성 여부가 상태 선택에 반영된다. [GCSS 속성과 지원 범위](GCSS_SPEC.md)

0.2 Core 생성 진입점은 흐름 문서의 C++ 헤더를 제공한다. `ScrollView`와 절대 `x/y`가 포함된 문서를 이 경로로 요청하면 원본 위치에 `E_CORE`를 표시한다. 동일 문서를 파일에 저장하고 로드하는 경로는 P5-08에서 연결했다. 기존 Settings DSL AOT·Preview 경로는 기존 CLI 옵션으로 실행할 수 있다. [제품 문서 IR](GXML_DOCUMENT_IR.md)

## 검증 결과

2026-11-25 Windows x64 MSVC Release의 CTest 77개와 설치 Core 소비자 1개가 통과했다. RelWithDebInfo의 `/EHsc /fsanitize=address /Zi` 구성에서 Core 상태·입력·배치와 두 GXML 테스트 5개가 통과했다. GXML 컴파일러의 Python 계약 테스트는 15개를 실행했다.

GXML과 독립 C++ 문서의 초기 화면, 포커스, 이름 삭제, 한글·이모지 편집, 눌림, 저장, 폭 축소에서 배치와 Mock DisplayList가 모두 일치했다. 생성 오류와 무변경 생성에서 마지막 헤더 바이트와 수정 시각을 확인했다. 기존 Settings의 AOT·Preview 5개 프레임과 DSL·헤더 지문도 이전 기준과 일치했다. [결과 요약](../benchmarks/results/phase4/2026-11-25/gxml-core-document-01/summary.json) · [7개 프레임](../benchmarks/results/phase4/2026-11-25/gxml-core-document-01/document-frames.txt)
