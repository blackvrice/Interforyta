# P8-05 Settings 테마 편집기와 라이브 미리보기

Windows Settings에서 `F9`를 누르고 Theme Editor의 값을 편집한다. 모든 필드가 유효해지면 같은 Settings 창에 새 스타일이 즉시 적용된다. 잘못된 값은 편집기 아래에 해당 필드와 수정 방법을 표시한다. 오류를 고치는 동안 Settings는 마지막 정상 스타일로 계속 동작한다.

| 편집 항목 | 입력 |
|---|---|
| `background`, `tile`, `ink`, `disabled` | `#RRGGBB` |
| `panel.padding`, `compact.padding` | 0~128 논리 단위 네 개, 왼쪽·위·오른쪽·아래 순서 |
| `gap`, `compact.gap` | 0~128 논리 단위 |
| `body.font`, `title.font` | 6~48 논리 단위. 현재 글꼴 종류 사용 |

어두운 테마와 밝은 테마의 마지막 정상 편집값은 Settings 창별로 따로 유지한다. `Reset theme`은 현재 모드의 기본 테마를 다시 적용한다. 이름·음량·Save 구독과 컴포넌트 세대는 테마 적용 중 유지된다. 편집기의 텍스트 필드를 클릭하면 일반 Windows 포커스 전환이 적용된다.

## 적용 범위

편집기는 기존 Settings `ThemeDefinition`의 토큰 값을 변경한다. 현재 너비 규칙과 상태 선택자는 기존 `StyleEngine`이 해석한다. 색상 변경은 기존 배치를 재사용하고, 레이아웃 속성이 바뀌면 다음 프레임에서 다시 배치한다. 한 번의 적용에 모든 편집값을 검증해 잘못된 필드가 있는 경우 전체 적용을 거부한다.

토큰의 핫 리로드 범위는 실행 중인 창의 스타일과 테마다. GCSS 파일 감시와 구문 진단은 P8-07의 언어 도구 범위에 속한다. 컴포넌트 구조와 C++ 코드 변경은 기존 빌드·재실행 경로를 사용한다.

## 재현

1. `F9`로 편집기를 열고 `background`에 `#2a7049`를 입력한다. 동일 Settings 창의 배경이 바뀐다.
2. `background`에 `#broken`을 입력한 뒤 `gap`을 `12`로 바꾼다. 오류가 `background`에 표시되고 이전 색과 간격이 유지된다.
3. `background`를 `#304860`으로 수정하면 두 필드가 함께 적용된다. `Reset theme`으로 기본 배경과 여백을 되돌린다.

```powershell
cmake --build build --config Release --target gui_core_settings gui_sdk_settings
ctest --test-dir build -C Release -R '^(core_settings_theme_preview_contracts|sdk_settings_warp_theme_editor)$' --no-tests=error --output-on-failure
```

Core Release 66개, 설치 소비자 1개와 설치 예제 19개, AddressSanitizer 14개, SDK·Settings 13개가 통과했다. WARP와 GTX 1660 SUPER에서 잘못된 초안 입력 후 마지막 정상 프레임을 유지했고, 초기화 결과는 기존 122,720픽셀과 일치했다. GTX의 D3D12 validation 오류는 0건이었다. [검증 원자료](../benchmarks/results/phase8/2026-11-25/theme-editor-01/summary.json)
