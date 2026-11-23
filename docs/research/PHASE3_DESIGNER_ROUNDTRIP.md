# Phase 3 Designer 편집 왕복

P3-01과 P3-06에서 같은 Editor Shell의 typed C++ 정의를 XML로 내보내고, XML에 반영된 편집을 다시 C++ Preview에서 실행했다. 등록 실험은 `p3-designer-roundtrip-v1`이다. Windows x64 MSVC 19.44 Release에서 화면을 열지 않고 실행했다. [등록 편집](../../fixtures/phase3-designer.json) · [실행 원자료와 해시](../../benchmarks/results/phase3/2026-11-23/designer-roundtrip-01/summary.json)

| 확인 항목 | 실행 결과 |
|---|---|
| C++·XML 문서 의미 | 기존 typed C++ Editor의 노드 정의를 내보내 원래 XML과 대조했다. 생성 XML을 다시 읽었을 때 순서, Stable ID 5개, 역할, 명령 및 바인딩 참조가 일치했다. |
| 묶음 편집과 이력 | Inspector에 한글·앰퍼샌드·따옴표를 포함한 접두사를 넣고 Viewport의 기본 위치와 크기를 한 트랜잭션으로 바꿨다. 적용·실행 취소·다시 실행에서 개정 0→1→2→3과 각 시점의 전체 문서를 검증했다. |
| 편집 거부 | 오래된 개정, 불일치하는 이전 값, 두 번째 편집의 잘못된 크기, 중복 대상, ID 변경을 거부했다. 다섯 번 모두 현재 문서·개정·실행 취소 및 다시 실행 이력이 보존됐다. |
| Preview 교체 | 초기 화면, 실제 선택 명령, XML 편집, 오류 이후 기존 핸들을 통한 입력, typed C++ 실행 취소, XML 다시 실행, typed C++ 최종 왕복 등 7프레임의 전체 노드·paint 기록을 독립 기대값과 비교했다. 선택 이후 모든 프레임의 Inspector는 `Camera`를 표시했다. 성공적으로 교체된 네 세션의 이전 핸들은 입력을 거부했다. |
| Preview 거부와 진단 | 이름 검사에서 `E_NAME`, 평가 단계에서 `E_LAYOUT`이 발생했다. 각각 `invalid-name.xml:7`의 `editor.inspector`, `invalid-layout.xml:6`의 `editor.viewport`로 연결했다. 두 실패 직후 마지막 유효 프레임의 전체 기록이 같았고 기존 입력 핸들이 동작했다. |

공통 문서는 하나의 평탄한 뷰와 알려진 노드 역할·명령·바인딩을 다룬다. Designer 모델은 개정과 이전 값을 확인한 뒤 값이 검증된 스냅샷을 커밋한다. Preview는 기존 환경으로 후보 세션을 만든 후 프레임을 평가하고 ID·역할을 검사한 뒤 활성 세션을 교체한다. typed C++ 경로는 기존 소스에 정의된 노드의 텍스트·배치를 연구용 TSV에서 읽는다. [편집 모델](../../tools/phase3_designer.py) · [C++ Preview](../../prototypes/phase3-markup/designer.cpp)

단일 실행에서 기준 문서 대조·XML 왕복은 0.612 ms, 편집된 문서의 XML 왕복 및 typed 입력 생성은 0.195 ms, 편집 XML의 DSL 변환은 0.170 ms였다. 네이티브 프로세스 경과 26.130 ms에는 프로세스 시작·입력 읽기·검증·전체 프레임 기록·종료가 포함된다. 두 프런트엔드 각각의 증분 빌드와 반복 Preview 갱신 비용은 `null`이다. [변환 및 프로세스 경과](../../benchmarks/results/phase3/2026-11-23/designer-roundtrip-01/summary.json)

G2는 **CONDITIONAL**, G3는 **BLOCKED**다. 후속 실행은 고정 Editor Shell의 같은 변경에서 두 경로의 증분 무효화 범위와 Preview 기록 반환 비용을 비교했다. P3-01은 중첩 컴포넌트와 여러 후보의 공통 편집 과제가 남았다. P3-06은 중첩 컴포넌트·스타일 소유권, 문서와 Preview를 함께 커밋하는 제품 경로, 사용자 C++ 소스 편집 경계, IDE 및 소비자 어댑터 검증이 남아 있다. [증분 변경 결과](PHASE3_EDITOR_INCREMENTAL.md) · [작업별 잔여 조건](../ROADMAP_STATUS.md#p3-01)

## 재현

MSVC x64 개발자 셸에서 Ninja Multi-Config로 빌드한다. Phase 3와 공유 DSL CTest 6개를 실행해 모두 통과했다. 마지막 명령은 새 폴더에 실행 입력, 프레임·진단 기록과 해시를 저장한다.

```powershell
cmake -S . -B out/phase3-designer-new -G "Ninja Multi-Config" -DBUILD_TESTING=ON -DGUI_BUILD_P3_MARKUP_STUDY=ON
cmake --build out/phase3-designer-new --config Release --target gui_phase3_markup gui_phase3_designer gui_dsl_component_tests gui_declarative_dsl_tests
ctest --test-dir out/phase3-designer-new -C Release -R '^(phase3_(markup|assessment|designer)_contracts$|dsl_named_component_contracts$|declarative_dsl_)' --output-on-failure
python tools/run_phase3_designer.py --executable out/phase3-designer-new/prototypes/phase3-markup/Release/gui_phase3_designer.exe --output out/phase3-designer-results-new
```
