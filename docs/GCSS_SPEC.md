# GCSS 언어와 CSS 호환 범위

GCSS(.gcss)는 GraphicsUI의 스타일·테마·애니메이션 작성 형식이다. CSS 선택과 cascade의 기본 의미를 따른다. 다음 표는 각 계층의 설계 방향과 실제 실행 범위를 기록한다. [CSS Syntax Level 3](https://www.w3.org/TR/css-syntax-3/) · [스타일 ADR](adr/0006-style.md)

| 계층 | 설계 범위 | 구현 상태 |
|---|---|---|
| Core | 공통 선택·크기·스타일·텍스트·표현 | 0.2 공통 문서에서 복합 선택·상속·테마 토큰·Core 컨트롤 상태 검증 |
| Native | 도킹·가상화·히트 테스트·플랫폼 및 테마 설정 | 규격 초안 |
| Graphics | 합성·GPU 효과·품질 및 캐시 설정 | 규격 초안 |
| Game | 화면/월드 UI와 게임 입력·안전영역 | 규격 초안 |

## 0.1 Settings 실행 규격

```css
TextBox { width: 160px; }
.field { width: 280px; color: #cddbee; }
#settings-username { width: 320px; }
```

지원하는 선택자는 타입, 단일 클래스, 단일 ID다. 속성별로 ID > 클래스 > 타입 순서를 사용하며 같은 우선순위는 나중 선언이 이긴다. GXML의 숫자 크기는 기본값이며 일치한 GCSS 크기로 덮어쓸 수 있다. 단순 식별자의 대소문자를 구분하며, 텍스트 색은 `#RRGGBB`를 소문자로 정규화한다. 크기는 정수 1~4096의 `px`로 표기하고 논리 픽셀로 사용한다. 한 규칙에 여러 선언을 둘 수 있고 세미콜론은 필수다. 공백과 블록 사이의 CSS 주석을 지원한다. 입력당 64 KiB, 128규칙, 규칙당 16선언 제한을 적용한다. Window의 표현 속성은 실험판에서 거부한다. [실행 예제](../prototypes/gxml/settings.gcss)

## 0.2 공통 문서 실행 규격

타입·클래스·ID·상태를 조합하며 `>` 자식과 공백 후손을 지원한다. `:root`는 최상위 Window, `:disabled`, `:focus`, `:hover`, `:pressed`는 실제 입력 컨트롤 상태를 가리킨다. `:active`는 `:pressed`와 같은 상태를 읽는다. 속성마다 특이도를 비교하고 동점이면 뒤 선언이 적용된다. [실행 예제](GXML_CORE_DOCUMENT.md)

| 속성 | 0.2 입력과 적용 |
|---|---|
| `width`, `height` | 정수 1~4096에 `px`를 붙인 논리 크기 |
| `padding`, `gap` | 정수 0~4096의 `px`. 패딩은 CSS 순서의 한 값~네 값 |
| `color`, `background-color` | `#RRGGBB` 또는 등록한 색상 `resource(id)`. 텍스트 색만 상속 |
| `font-id`, `font-size` | 글꼴 ID는 양수 또는 등록한 글꼴 `resource(id)`. 크기는 1~4096 논리 `px`. 두 속성은 모두 상속 |
| `--token` | `:root`에서 테마 토큰을 정의하고 `var(--token)`으로 참조. 누락과 순환은 원본 진단 |

대소문자를 구분하며 세미콜론, UTF-8 64 KiB, 128규칙, 규칙당 16선언을 적용한다. 0.2 선택자 하나는 최대 여덟 부분까지 허용한다. 블록과 선택자 사이에 주석을 둘 수 있다.

| CSS 분류 | 제품 후보와 검증 기준 |
|---|---|
| 선택자·cascade | Attribute, Child, Descendant, 상태와 상속. 복합 선택의 우선순위·상태 변경 무효화를 기준 CSS와 대조한다. |
| 제약·배치 | Flex, Grid, Position, min/max, margin/padding, 크기 단위. Core measure/arrange가 상태와 창 크기 변경을 처리한다. |
| 색·표현 | RGB/RGBA/HSL, 배경·gradient·image, border/radius, shadow·opacity·transform, 글꼴·정렬·간격. |
| 변수·반응형 | 사용자 속성, `var()`, `calc()`, `min()`, `max()`, `clamp()`, 미디어·컨테이너 질의. 토큰 해석과 순환 검증이 필요하다. |
| 동적 동작 | hover/active/focus/disabled, transition/animation/keyframes. 시간과 사용자 설정은 런타임 입력이다. |

미지원 선언·조합자는 진단한다. `@import`와 `url()`은 실험판에서 거부한다. 제품의 이미지·폰트·셰이더는 패키지 리소스 계약을 거친다.

## Native 확장 초안

`layout-mode`, 도킹 위치·우선순위, virtualization 정책·버퍼, hit-test, pixel-snap, 타이틀 바 높이와 커서를 typed 설정으로 등록한다. `:pressed`, `:selected`, `:dragging`, `:drag-over`, `:expanded`는 호스트에서 발행한 상태를 읽는다. `@platform`, `@theme`, `@resource`의 구체 문법은 플랫폼·리소스 검증에서 결정한다. 창·도킹·가상화 동작은 Runtime/Control이 구현한다. CSS와 의미가 충돌하는 이름은 확장 접두사를 검토한 뒤 확정한다.

## Graphics 확장 초안

합성 레이어, 등록된 shader ID와 typed 파라미터, blur/shadow 품질, 렌더 스케일, blend, AA, clip, backdrop과 render-cache를 GPU 기능 레지스트리에 연결한다. 캐시·품질 설정은 어댑터가 메모리·capability에 맞게 선택하는 힌트다. 필수 기능의 미지원은 오류로 보고하고 선택 효과의 저하 정책을 소스 진단과 지원표에 남긴다. 셰이더 유효성·자원 한도·렌더 출력 일치를 백엔드별로 검사한다. [어댑터 ADR](adr/0008-sdk-adapter.md)

## Game 확장 초안

screen/world-space, billboard, anchor·safe-area·UI scale, depth test/write, distance scale, input-mode·gamepad focus는 선택형 게임 모듈의 후보 계약이다. 사용하지 않는 호스트는 해당 레지스트리와 렌더 경로를 구성하지 않는다. 게임 시뮬레이션·입력·스크립트는 소비자 어댑터에서 연동한다. [Sandbox 연동](GXML_COMPILER.md#sandbox-연동과-배포)
