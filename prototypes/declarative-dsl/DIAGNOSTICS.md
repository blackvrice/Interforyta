# AOT source mapping과 증분 입력

`codegen.cpp`는 생성 C++에 표현식별 DSL `#line`과 source anchor marker를 넣는다. 다른 C++ 코드는
generated header의 물리 행으로 복구한다. 빌드의 Python sealing 단계가 SHA-256으로 묶인
`generated_renderers.hpp.map.json`을 만든다. 이 map은 runtime에 필요하지 않다.

```powershell
python tools/dsl_source_map.py --header out/authoring-contract/prototypes/declarative-dsl/generated/generated_renderers.hpp --map out/authoring-contract/prototypes/declarative-dsl/generated/generated_renderers.hpp.map.json --diagnostics out/compiler.log --output out/mapped-diagnostics.json
```

native compiler가 보고하는 열과 DSL 열은 다르다. map이 표현식 하나로 식별할 때만 DSL 열을 지정하고,
동일 DSL 행의 복수 표현식은 후보를 반환한다. 원문 C++ 진단과 column은 따로 유지한다.
hash가 맞지 않는 오래된 map/source/header와 누락·중복 marker를 거부한다.
보존한 map 옆에 같은 이름·hash의 `.gui`가 있으면 archive source로 사용할 수 있다.

`interpreted.hpp`만 원문 embed에 의존한다. domain header와 AOT frontend/host는 embed에서 분리했다.
생성 command는 성공 stamp를 output으로 쓰고 header/map은 byproduct다. 위치를 바꾸지 않는 trailing
comment는 map의 원본 hash를 갱신하지만 native 함수가 같으면 host 재컴파일을 요구하지 않는다.
DSL text/구조/위치가 바뀌면 generated C++나 source mapping도 달라질 수 있다.

[실험 규약과 명령](../../docs/research/DSL_INCREMENTAL_PROTOCOL.md). 현재 검증 대상은 Windows/MSVC이며
cross-compile host tool, 전체 IDE 연동과 모든 compiler 진단 형식은 후속이다.
