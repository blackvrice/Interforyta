# GXML 언어 및 스키마

GXML(.gxml)은 GraphicsUI의 공식 선언형 작성 형식이다. 이 문서는 0.1.0 Settings 실행 문법과 0.2 개발 범위를 설명한다. C++ Builder와 GXML은 동일한 UI 문서·등록 타입·명령 계약을 목표로 한다. XML 1.0의 네임스페이스와 문자 인코딩을 사용하고 XML 구문 분석과 GXML 의미 검사를 분리한다. [0.2 등록 스키마와 검증](GXML_SCHEMA.md) · [XML 1.0](https://www.w3.org/TR/xml/) · [Expat 파서](https://docs.python.org/3/library/pyexpat.html) · [작성 방식 ADR](adr/0010-gxml-gcss.md)

## 실행 가능한 문법

```xml
<Window xmlns="urn:graphics-ui:gxml" id="settings-root">
  <TextBox id="settings-username" class="field" x="24" y="72" width="200" height="32"
           text="{Binding username, Mode=TwoWay}" onChange="set_username"/>
  <TextBlock id="settings-name" x="24" y="116" width="300" height="32" text="{Binding username}"/>
  <Button id="settings-save" x="24" y="160" width="160" height="32" text="저장"
          enabled="{Binding valid}" onClick="save"/>
</Window>
```

| 요소 | 0.1.0 실험판 스키마 |
|---|---|
| Window | 문서 루트 하나. `id` 필수, `class` 선택. 기존 호스트의 Viewport를 채운다. |
| TextBlock | 텍스트 리터럴 또는 문자열 OneWay 바인딩을 표시한다. |
| TextBox | 문자열 TwoWay 바인딩과 같은 필드의 `onChange` 설정 명령이 필요하다. |
| Button | 텍스트와 선택적인 `enabled` 불리언 OneWay 및 인자 없는 `onClick` 명령을 지원한다. |

모든 자식은 leaf다. `id`는 소문자 ASCII로 시작하며 소문자·숫자·하이픈을 합쳐 최대 64자다. 문서에서 고유해야 한다. `class`는 공백으로 구분한 클래스 최대 8개다. 자식의 `x`, `y`는 0~4096, `width`, `height`는 1~4096의 정수 논리 픽셀이다. 크기 최종값은 일치하는 GCSS 규칙 또는 속성에서 얻는다. 표시 텍스트는 속성에 둔다. 개발 예제의 문서와 런타임은 등록된 Settings 스키마를 사용한다. [실행 예제](../prototypes/gxml/settings.gxml) · [GCSS 우선순위](GCSS_SPEC.md)

## 바인딩과 명령

| 방식 | 동작 | 상태 |
|---|---|---|
| OneWay | 모델의 typed 필드를 읽어 속성을 갱신한다. `{Binding username}` 기본. | 문자열·버튼 활성화 검증 |
| TwoWay | 필드 읽기와 등록된 쓰기 명령을 짝지어 검증한다. 실험 Settings는 `set_<field>` 이름 규칙을 쓴다. | 문자열 입력·한글 및 Save 연동 검증 |
| OneTime | 생성 때 한 번 읽고 구독을 만들지 않는다. | 제품 문법 후보 |
| OneWayToSource | UI 변경을 명시적 쓰기 명령으로 보낸다. | 제품 문법 후보 |
| Computed | 읽기 전용 파생값과 의존성을 읽는다. 순환은 발행 전에 진단한다. | P2 상태 경계, GXML 연동 예정 |
| Collection | 원소 스키마, 반복 키, 순서와 부분 갱신 규칙을 검증한다. | 기존 DSL 실험, GXML 연동 예정 |
| Command | 호스트가 등록한 ID·인자 타입으로 이벤트를 검증한다. | Settings의 클릭과 문자열 변경 검증 |

일반 제품 스키마는 타입별 허용 속성·자식 슬롯·필수 항목·기본값·이벤트 시그니처·쓰기 명령과 API 버전을 제공한다. AOT는 이를 읽어 이름과 타입을 확인하고 배포 후보는 조회를 컴파일한 속성·명령 참조로 바꾼다. 읽기 변경 감지는 ADR의 typed 트랜잭션과 observable·computed를 기본으로 검토한다. Observer 또는 Signal의 비용은 같은 입력의 알림 수·시간·보유 메모리로 비교한다. [상태 ADR](adr/0003-state.md)

## 제품 문법 초안과 검증

- `Panel`, `Grid`, `StackPanel`, `FlexPanel`, `DockPanel`, `Canvas`, `ScrollView`와 여러 Window는 슬롯 및 레이아웃 스키마에 등록한다. Grid의 행·열·span, Stack의 방향, Flex의 정렬, Dock의 영역을 자료로 선언한다.
- `Component`, `Template`, 조건·키 반복, 가상화, `Resource`, 다국어 키, 접근성 role·name·action, 사용자 컨트롤과 모듈 네임스페이스는 제품 후보 문법이다. 호스트 상태 변경과 가상화 동작은 Runtime이 소유한다.
- 0.2 검증은 등록 속성·슬롯·리소스 타입과 컴포넌트·바인딩·리소스의 순환을 검사한다. 0.2 GXML 오류에는 시작 태그의 줄과 열이 있다. 속성 및 GCSS의 상세 범위, Designer·LSP에서의 같은 레지스트리 사용은 후속 범위다. [0.2 등록 스키마와 검증](GXML_SCHEMA.md)
- Settings 네이티브 생성은 각 원본 64 KiB, Window 하나와 leaf 128개를 적용한다. DTD·사용자 엔터티 선언·외부 엔터티·처리 명령을 거부한다. 입력 파일은 신뢰된 호출자가 지정한다. 제품 런타임은 패키지 리소스 할당량과 권한을 별도로 검증해야 한다. [보안·리소스 설계](GXML_COMPILER.md#리소스와-보안)
