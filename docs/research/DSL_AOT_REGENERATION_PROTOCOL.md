# P2-04 AOT 생성 계약 변경·증분 재생성 규약

[고정 행렬](../../fixtures/dsl-aot-regeneration.json)은 생성 `CompiledView`의 schema/action metadata가
원본 C++ 선언과 DSL 변경을 따라가는지 검사한다. 빌드 속도 비교나 최종 문법 선정 과제가 아니다.
[생성 계약 API](DSL_AOT_BINDING_PROTOCOL.md) · [기존 문구·진단 증분 검사](../../prototypes/declarative-dsl/DIAGNOSTICS.md)

## 격리와 실행

`verify_dsl_aot_regeneration.py`는 source manifest에 포함된 입력을 `out/`의 새 source snapshot에
바이트 단위로 복사한다. snapshot의 `empty_schema.hpp`와 `empty_schema.gui`만 변경하고,
MSVC/Release의 실제 CMake target `gui_aot_regeneration_probe`를 증분 빌드한다.
workspace와 증거 저장 경로는 서로 겹칠 수 없고 기존 증거를 덮어쓰지 않는다.

```powershell
python tools/verify_dsl_aot_regeneration.py --workspace out/aot-regeneration/my-run --output out/my-regeneration-evidence
```

기본 생성 계약만 검사하려면 기존 build에서 probe를 빌드하고 다음을 실행한다.
이 경로는 CTest에 포함한다. 전체 14회 snapshot 빌드는 명시적 명령으로 실행한다.

```powershell
cmake --build out/authoring-contract --config Release --target gui_aot_regeneration_probe --parallel 2
python tools/verify_dsl_aot_regeneration.py --check --build out/authoring-contract --output out/my-probe-evidence
```

## 고정 변경 행렬

| 단계 | 변경·기대 |
|---|---|
| bootstrap / no-op | 최초 생성·실행 후 같은 입력으로 재빌드하지 않음 |
| schema-type / schema-no-op | 빈 tags의 title을 string→bool, 소비 표현식을 `string(tag.title)`로 변경; metadata와 실행 반영·이후 무변경 검사 |
| schema-add | tags에 사용하지 않는 priority:int 추가; DSL 변경 없이 C++ 선언만으로 재생성 |
| action-type-error | increment_entry 인자를 string→null, callback을 Alpha 대상으로 조정; DSL은 string 유지해 `E_TYPE` |
| action-recovery / action-no-op | DSL의 argument property를 생략해 null 인자로 실행 복구·이후 무변경 검사 |
| action-missing-error / action-missing-retry | C++ action 이름 변경, DSL은 이전 이름 유지; 두 연속 빌드 모두 `E_NAME` |
| action-rename | DSL도 새 이름으로 맞춰 생성 metadata·버튼 실행 복구 |
| syntax-error | 마지막 DSL 입력에 구분자 오류를 넣어 `E_PARSE` |
| restore / restore-no-op | 원본 C++·DSL로 복귀해 실행·이후 무변경 검사 |

총 14회 build, 의도한 실패4회, 정상 recording10개·30 frame이다. 오류는 고정한 부정 검사다.
실패한 build의 이전 실행 파일은 실행하지 않는다. 최종 snapshot과 사용자 source manifest 모두
최초 값과 일치해야 한다. 마지막 입력 오류는 앞선 다른 DSL 입력을 처리한 뒤에도 기존 출력을
덮어쓰지 않는지 확인한다.

## 실제 확인하는 값

probe는 초기 빈 목록 → load_entries → 실제 Alpha 버튼 갱신의 3 frame을 출력한다.
독립 Python oracle이 전체 node/paint, schema의 모든 scalar·collection·field 타입,
참조 action 이름·인자 타입, frontend0/compiled3/interpreted0, 종료 뒤 handle 거부를 대조한다.
화면이 같은 빈 tags 상태에서도 이전 metadata를 받아들이면 실패한다.

각 build 전후 header/map/stamp·generator exe/object·host exe/object·domain 입력 header의
SHA-256/mtime/bytes를 남긴다. 무변경 build는 동일해야 한다. C++ domain 수정은 frontend를
재컴파일하고, DSL만 수정한 복구는 frontend를 재컴파일하지 않아야 한다.
성공 변경은 header/map/host 갱신, 실패는 마지막 정상 header/map/host 불변과 원문 file:line:column
진단을 요구한다. 실패한 stamp는 빌드 도구가 지울 수 있어 보존 대상으로 삼지 않는다.

매 process의 실제 snapshot manifest와 명령·stdout/stderr·exe hash를 보존한다.
성공 단계별 header/map과 원문 입력을 복사하고 source map을 hash로 검증한다.
summary는 각 증거 파일의 SHA-256과 parent source commit/manifest를 연결한다.
변경별 snapshot에는 별도 Git commit을 만들지 않으며 parent commit을 변경별 commit으로 해석하지 않는다.

## 범위와 한계

frontend의 parse/type/name 오류에서 기존 생성물 보존과 복구를 확인한다. OS crash·디스크 쓰기 실패·
동시 writer에 대한 두 파일 publication의 원자성은 검증하지 않는다. 같은 schema의 UI 변경 검사는
기존 문구 증분 검사에서 다룬다. 생성 metadata는 신뢰하는 C++이며 callback 구현의 일반 정확성을
증명하지 않는다. AST 비교·GPU/픽셀·실제 input·성능 순위·일반 compiler/IDE는 별도 과제다.
