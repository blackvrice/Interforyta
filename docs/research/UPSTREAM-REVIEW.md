# 고정 버전의 변경 이력·이슈 검토

검토일: 2026-10-27. [기계 판독 기록](UPSTREAM-REVIEW.json).
공식 release/source/선정 이슈를 검토했다. 전수 결함 조사나 라이브러리 안정성 순위가 아니다.

| 대상 | 확인한 공식 근거 | 연구에 반영할 사항 | 확인하지 않은 사항 |
|---|---|---|---|
| Qt 6.8.3 | 고정 commit의 TextInput history에서 선택 해제 동작 수정 확인 | click/tap 이전 selection, press/release 후 caret·selection을 별도 시험 | QTBUG tracker 본문 접근 불가; issue의 현재 상태를 추정하지 않음 |
| Slint 1.13.1 | patch changelog와 #9335의 C++ live-preview 헤더 누락 보고/종결 확인 | preview 설치·헤더·컴파일 성공을 화면 표시와 별도 검증 | 이 프로젝트의 live preview 성공·성능은 아직 미측정 |
| ImGui 1.92.1 | release에서 texture/font 변경과 Vulkan 동기화 수정 #8772 확인 | font atlas upload의 read/write lifetime·validation을 검사 | 현재 OpenGL2 host에 Vulkan 이슈가 재현된다고 주장하지 않음 |
| RmlUi 6.1 | release의 fractional layout rounding 개선, #630 composition API 명시화 확인 | fractional DPI 경계, text 편집과 composition 상태 전이를 따로 시험 | Win32 IME가 모든 언어/장비에서 검증됐다고 주장하지 않음 |

## Qt

[고정 버전 이전 TextInput 수정](https://github.com/qt/qtdeclarative/commit/e87e786111dfc8f5d880f34f0bdf32188852cb6f)은
선택 중인 텍스트에서 클릭/탭한 후 선택을 해제하는 동작을 다룬다. commit message가 QTBUG-127440을
참조한다. issue tracker의 본문은 열람할 수 없었으므로 그 상태·추가 논의는 미확보다.
고정 버전의 [binding 문서 소스](https://github.com/qt/qtdeclarative/blob/2ec235a2235a119887683e55787b93f99dc5f12f/src/qml/doc/src/qmllanguageref/syntax/propertybinding.qdoc)도
확인했다. 대입에 의한 binding 해제를 의도한 변경과 실수로 구분하는 디버깅 과제를 둔다.

## Slint

[고정 changelog](https://github.com/slint-ui/slint/blob/70ad5e38344ed600c2fc763da9787f2e7ef3db7f/CHANGELOG.md)와
[공식 이슈 #9335](https://github.com/slint-ui/slint/issues/9335)를 함께 확인했다.
1.13.1 변경 이력이 C++ preview 헤더 문제의 수정을 명시한다. 현재 연구 프로젝트에서는 별도
설치/preview 시험이 남아 있으므로 compiler가 성공했다는 이유로 preview도 성공 처리하지 않는다.

## Dear ImGui

[1.92.1 release](https://github.com/ocornut/imgui/releases/tag/v1.92.1)와
[Vulkan texture synchronization 변경 #8772](https://github.com/ocornut/imgui/pull/8772)를 확인했다.
release는 해당 수정을 포함한 것으로 설명한다. GitHub의 closed 상태만으로 merge 여부를 추론하지 않는다.
현재 사용 중인 backend는 OpenGL2이므로 Vulkan 변경을 현재 측정값의 원인으로 해석하지 않는다.

## RmlUi

[6.1 release](https://github.com/mikke89/RmlUi/releases/tag/6.1)는 fractional element 경계의
pixel rounding을 다룬다. [#630](https://github.com/mikke89/RmlUi/pull/630)은 composition을
일반 텍스트 대입과 구분해 API 인자로 다루는 변경이다. 고정 Win32 backend/source 및 changelog에서
IME 경로를 확인했지만 실제 한글 composition/caret/candidate-window 시험은 Phase 7에 남긴다.

## 결론의 범위

공통 fixture는 기능 동작과 플랫폼 동작을 나누어 검사해야 한다. 사용 중인 backend와 다른 backend의
이슈를 성능 원인으로 연결하지 않는다. 버전별 API/tooling 변경이 있으므로 exact pin·원시 결과·실행 파일
identity가 필요하다. 최종 GraphicsUI 작성 방식 또는 엔진 구조의 선택 근거는 아직 충분하지 않다.
