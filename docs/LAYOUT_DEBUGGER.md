# P8-02 레이아웃 디버거

Settings에서 `F12`를 누르고 컨트롤을 `Ctrl+클릭`하면 해당 노드의 로컬 최소·최대와 선호 크기, 부모가 제공한 제약, 적용된 박스 제약, 패딩을 뺀 콘텐츠 제약을 볼 수 있다. 자연 크기, 측정 크기, 배치 사각형, 잘린 히트 영역과 overflow가 함께 표시된다. 콘솔의 `gui_core_inspector`에서도 같은 보고서를 조회한다.

보고서의 `Layout rebuilt`는 창 크기, 트리 개정, 스타일, 언어 팝업, 최초 레이아웃 또는 진단 활성화 중 적용된 원인을 표시한다. 다음 프레임이 기존 배치를 재사용하면 `Layout reused`와 `Last rebuild`가 나타난다. Windows에서는 인스펙터가 열려 있는 동안 진단을 수집한다.

## 오류 재현

`gui_core_inspector`를 실행해 다음 명령을 입력한다.

```text
select 10
resize 180 145
tree
layout-probe
quit
```

1. `resize`는 실제 Settings의 Save를 클리핑하고 새 뷰포트 때문에 배치가 다시 계산됐음을 보여준다. `tree`는 같은 크기로 다시 그려 배치가 재사용되고 직전 재계산 원인이 유지되는지 보여준다.
2. `layout-probe`의 첫 행은 너비 80만 제공하는 부모 안에 최소 너비 120인 leaf를 배치한다. 실제 측정 너비는 80, overflow는 40이다. 보고서는 부모 제약이 로컬 최소 너비보다 우선한 위치를 표시한다.
3. 같은 입력을 다시 사용하면 실제 intrinsic 호출 없이 캐시 적중이 보고된다. 부모를 좁히면 콘텐츠 제안 변경, 내용 개정을 올리면 intrinsic 개정 변경, 측정 사이에 숨겼다가 다시 표시하면 가시성 개정 변경이 보고된다.
4. 로컬 최소 120에 최대 40을 지정하면 해당 세대의 스타일 오류가 반환된다. 잘못된 제약을 고치면 시험 전에 성공한 캐시가 다시 재사용된다.
5. Flex 재현은 자연 제안과 최종 배정 제안을 기록하고, 최종 배치의 크기와 히트 사각형이 진단 없이 계산한 결과와 일치하는지 확인한다.

## Core 계약

`measureLayout(snapshot, nodes, viewport, diagnostics)` 또는 `cache.measure(snapshot, nodes, viewport, diagnostics)`에 `LayoutDiagnostics`를 전달한다. 성공 기록의 `nodes`는 유효하게 표시된 노드의 최종 계산을 세대 핸들로 식별한다. 루트의 부모 제약은 뷰포트 제약이다. `intrinsic`은 실제 intrinsic 조회 시도와 같은 패스 안에서의 콘텐츠 크기 재사용을 평가 순서로 기록한다. Flex에서 같은 박스 평가 자체가 재사용되면 별도의 intrinsic 조회 항목이 생기지 않는다.

캐시 실패 이유는 동일 세대의 이전 항목을 기준으로 가시성, 내용 개정, 콘텐츠 제안 순으로 판정한다. 앞선 측정에서 이미 제거된 캐시 항목은 `cold`로 나온다. 실패 기록에는 오류와 확인 가능한 컴포넌트가 남으며 계산 도중의 배열은 비워진다. 캐시의 재진입 호출에서 반환된 `busy`는 진행 중인 진단 기록에 영향을 주지 않는다. 진단 인자를 사용하는 코드는 SDK 없이 설치된 Core에도 연결된다.

## 검증 명령

```powershell
cmake --build build --config Release --target gui_core_inspector
ctest --test-dir build -C Release -R '^core_layout_debugger_contracts$' --no-tests=error --output-on-failure
```

Windows Release 64개, 설치 소비자 1개와 설치 예제 17개, AddressSanitizer 10개, SDK·Settings 회귀 11개를 통과했다. 격리된 Win32 패널에서 뷰포트 변경과 다음 프레임의 재사용 보고서를 확인했다. [콘솔 재현과 검증 원자료](../benchmarks/results/phase8/2026-11-25/layout-debugger-01/summary.json)
