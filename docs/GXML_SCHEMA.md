# GXML 0.2 등록 스키마 검증

`gxmlc.py --validate`는 GXML 문서를 읽어 등록 타입, 속성 타입·기본값, 슬롯, 명령 시그니처와 참조를 검증한다. `--describe-schema`는 같은 레지스트리에서 타입과 한도를 JSON으로 출력한다. 기존 Settings 네이티브 생성도 이 레지스트리의 0.1 호환 항목을 사용한다. [등록 문서 예제](../prototypes/gxml/registered.gxml) · [호스트 모델 예제](../prototypes/gxml/registered.model.json)

```powershell
python tools/gxmlc.py --describe-schema
python tools/gxmlc.py --validate --markup prototypes/gxml/registered.gxml --model prototypes/gxml/registered.model.json
```

예제는 `0.2-schema-preview`에서 요소 13개, 로컬 컴포넌트 1개, 리소스 3개를 검증한다. GXML 의미 오류의 위치는 시작 태그 기준 `file:line:column`이다. 이어 오류 코드와 속성 또는 참조 이름이 나온다. 모델 JSON의 구문 오류는 실제 줄과 열을, 등록 계약 오류는 파일의 시작 위치와 해당 등록 이름을 표시한다.

## 타입과 슬롯

모든 GXML 요소의 URI는 `urn:graphics-ui:gxml`이다. 기본 네임스페이스와 `ui:`처럼 같은 URI에 매핑된 접두사를 모두 사용할 수 있다. 속성은 비한정 이름을 쓴다. `id`는 소문자 ASCII로 시작하는 64자 이하의 문서 고유 이름이다.

| 타입 | 등록된 자식 슬롯과 속성 |
|---|---|
| `Window` | 유일한 문서 루트. 시각 자식은 `content`, `Component`·`Resource` 선언은 `definitions` |
| `Panel`, `StackPanel`, `Grid`, `FlexPanel` | 시각 자식을 받는 `content`. `StackPanel`·`FlexPanel`의 기본 방향은 `vertical`, `Grid`의 기본 열 수는 `1` |
| `ScrollView` | `content` 시각 자식 정확히 하나 |
| `TextBlock`, `TextBox`, `Button` | 자식 없는 컨트롤. 문자열, 글꼴 ID, 색상과 타입별 바인딩·이벤트 계약 |
| `Component`, `Template`, `Use` | `Component`나 `Template`에 시각 루트 하나를 등록한다. `Use`의 `component`는 해당 문서의 선언 ID를 가리킨다. 전방 참조를 확인하고 순환 경로를 진단한다. |
| `Resource` | `text`, `color`, `font` 값 또는 동일 타입의 `{Resource id}` 별칭. 색은 `#RRGGBB`, 글꼴은 호스트의 양수 글꼴 ID |

생략된 `slot`은 자식 타입에 따라 `content` 또는 `definitions`가 된다. 명시한 슬롯은 부모의 등록과 자식 범주를 둘 다 충족해야 한다. 일반 슬롯은 최대 128개를 받는다. 원본마다 UTF-8 64 KiB, XML 요소 512개, 깊이 32, 시작 태그당 일반 속성 16개를 적용한다. DTD, 사용자 엔터티, 외부 엔터티, 처리 명령을 거부한다. 리소스 참조는 문서 안에 등록된 타입과 ID를 통해 해석한다.

## 호스트 모델과 참조 검사

선택적인 `--model` 입력은 `format: 1`, `fields`, `commands`를 가진 JSON이다. 호스트가 등록 이름을 공급하며 각 그룹은 최대 128개를 받는다. 필드 타입은 `text`, `bool`, `integer`, `number`다. `depends`가 있는 필드는 읽기 전용 계산 필드다. 필드 이름, 의존 관계, 누락된 대상과 순환을 확인한다. 명령에는 `argument`와 선택적인 `writes`를 등록한다. `argument: null`은 인자가 없는 명령이다. `writes`는 인자 타입과 일치하는 쓰기 가능한 필드를 가리킨다.

`TextBox.text`는 문자열 `TwoWay` 바인딩과 같은 필드를 쓰는 `onChange` 명령을 요구한다. `TextBlock.text`와 `Button.text`는 리터럴 또는 문자열 `OneWay`를 사용한다. `Button.enabled`는 불리언 리터럴 또는 같은 타입의 `OneWay`를 사용한다. `Button.onClick`에는 인자 없는 등록 명령이 필요하다.

`--validate`는 등록된 문서의 구조와 의미를 검증한다. `--compile-core`가 실행을 지원하는 타입의 템플릿을 펼치고 GCSS를 적용한다. [공통 문서 생성과 실행](GXML_CORE_DOCUMENT.md)

## 검증 결과

Windows Release CTest 76개와 AddressSanitizer의 GXML 종합 계약 1개가 통과했다. GXML 종합 계약에는 Python 11개와 기존 Settings 실행이 포함된다. 새 진입점에서 슬롯, 리소스 타입, 이름공간, 깊이, 미등록 명령과 세 종류 순환의 오류를 재현했다. 기존 AOT·Preview는 각각 다섯 프레임이 과거 기록과 일치했고, 소스 맵과 생성물 지문도 일치했다. [검증 요약과 원자료](../benchmarks/results/phase4/2026-11-25/gxml-schema-01/summary.json)
