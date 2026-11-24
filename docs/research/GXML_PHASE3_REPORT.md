# P3 GXML·GCSS 컴파일러 실험

2026-11-24에 Settings의 같은 GXML/GCSS 입력을 해석용 중간 문서와 생성 C++로 빌드했다. Windows x64 MSVC 19.44 Release에서 전체 노드·paint 기록 **5프레임**과 Save 횟수가 일치했다. 해석 경로는 초기 실행에 DSL 프런트엔드를 1회 호출했고 C++ AOT는 0회 호출했다. 빈 작업 디렉터리에서 AOT를 실행했다. [예제](../../prototypes/gxml/settings.gxml) · [수정 후 실행 인덱스](../../benchmarks/results/phase3/2026-11-24/gxml-compiler-02/summary.json)

- 타입·클래스·ID의 GCSS 우선순위와 같은 우선순위의 나중 선언을 확인했다. 한글·이모지 TwoWay 입력과 OneWay 표시, 유효하지 않은 Save 거부가 일치했다.
- 이름·타입 오류 3건을 GXML 원본 줄로 매핑했다. XML DTD·처리 명령·UTF-16 선언과 잘못된 네임스페이스, GCSS 외부 로드·미지원 문법·크기·규칙 수의 거부를 확인했다. 고정 시드 돌연변이 256건으로 파서 예외와 결정론을 검사했다.
- 다른 출력 디렉터리에서 세 산출물 바이트와 맵의 해시가 일치했다. 변동이 없을 때 파일 수정 시각과 Ninja 작업이 그대로였다. GCSS의 너비 변경을 개발 경로에 반영했고 잘못된 바인딩 빌드 뒤 기존 산출물을 확인했다.
- Windows Release CTest **16개**, ASan 컴파일러·실행기 CTest **1개**가 통과했다. Python/Expat에는 자체 ASan 빌드를 사용하지 않았다. [ASan 컴파일 명령](../../benchmarks/results/phase3/2026-11-24/gxml-compiler-02/asan-compile-evidence.json)

## 성능 측정

Intel Core i7-14700K의 MSVC Release 동일 바이너리에서 경로당 별도 프로세스 4개를 교대로 실행했다. 프로세스당 준비 16회와 측정 96회를 사용했다. 네이티브 프로세스에서 새 세션을 만들고 첫 프레임의 노드와 paint를 준비하는 CPU 구간의 값이다. 원본 읽기·XML/GCSS 파싱의 CLI 비용·프레임 직렬화·프로세스 시작·GPU·표시는 시계 범위 밖이다.

| 경로 | 표본 | 중앙값 | P95 |
|---|---:|---:|---:|
| 중간 문서 해석 | 384 | 21.30 µs | 23.50 µs |
| 생성 C++ AOT | 384 | 9.70 µs | 10.30 µs |

산출물은 중간 문서 661 B, 생성 헤더 9,217 B, 원본 맵 5,537 B다. 해석과 AOT가 모두 들어 있는 측정 실행 파일은 233,472 B였다. 런타임 RAM/VRAM, 프로세스 시작, 바이너리별 크기, 빌드 시간 분포와 경쟁 프레임워크는 이번에 측정하지 않았다. C++ 코드 생성 외 Binary UI·Bytecode·Hybrid와 전체 스키마·Designer·LSP는 후속 작업이다. [출력 방식과 공통 벤치마크 계획](../GXML_COMPILER.md#aot-출력-후보와-측정-계획)

## CMake 증분 검증

최초 격리 사본에서 GCSS의 입력 너비를 320px에서 312px로 바꾸면 헤더가 생성됐지만 MSVC/Ninja의 include 의존성 추적이 누락되어 예제 실행 파일은 320을 출력했다. 생성 헤더를 예제 오브젝트의 직접 의존성으로 선언했다. 새 격리 사본에서 수정 시 생성기 실행 파일이 그대로였고 새 AOT 출력은 312였다. 값이 0인 수정은 GCSS 원본 위치로 거부됐고 직전 산출물 세 개의 해시를 보존했다. 원복 후 원본의 해시와 동일했고 이어진 무변경 빌드는 0작업이었다. [CMake 의존성](https://cmake.org/cmake/help/latest/prop_sf/OBJECT_DEPENDS.html) · [최초 실패](../../benchmarks/results/phase3/2026-11-24/gxml-compiler-incremental-01/initial-failure/edited-aot.json) · [최종 증분 검증](../../benchmarks/results/phase3/2026-11-24/gxml-compiler-incremental-01/verified/summary.json)

## 재현

컴파일 시 Python 3.11 이상과 C++23 컴파일러가 필요하다. Windows의 MSVC 개발자 셸에서 다음을 실행한다. 프로젝트 옵션 두 개로 기존 생성기를 재사용하는 독립 예제를 빌드할 수 있다.

```powershell
$b = 'out/gxml-repro'
cmake -S . -B $b -G 'Ninja Multi-Config' -DBUILD_TESTING=ON -DGUI_BUILD_GXML_STUDY=ON
cmake --build $b --config Release --target gui_gxml_study
ctest --test-dir $b -C Release -R '^gxml_compiler_contracts$' --no-tests=error --output-on-failure
$exe = "$b/prototypes/gxml/Release/gui_gxml_study.exe"
$ir = (Resolve-Path -LiteralPath "$b/prototypes/gxml/generated/layout.gui").Path
& $exe --preview $ir
& $exe --aot
& $exe --bench --preview $ir
& $exe --bench --aot
```

입력 두 개의 경로를 명시해 SDK와 GPU 없이 각각 컴파일할 수 있다. 생성물은 지정한 폴더에 쓴다.

```powershell
python tools/gxmlc.py --markup prototypes/gxml/settings.gxml --style prototypes/gxml/settings.gcss `
  --codegen "$b/prototypes/declarative-dsl/Release/gui_dsl_codegen.exe" --output out/gxml-manual-repro
```

Windows ASan은 별도 빌드 폴더에서 `-DCMAKE_CXX_FLAGS="/fsanitize=address /Zi"`와 `-DCMAKE_EXE_LINKER_FLAGS="/INCREMENTAL:NO /DEBUG"`를 넣어 같은 CTest를 실행한다.

GitHub Actions에서 수정 커밋 `72f8122`의 Windows Server 2022, Ubuntu 24.04, macOS 15가 모두 독립 옵션 빌드와 `gxml_compiler_contracts`를 통과했다. 이 실행의 범위는 headless 컴파일·의미 및 프레임 계약이다. 제품 Surface·GPU·IME 지원은 플랫폼별 수용이 필요하다. [CI 구성](../../.github/workflows/gxml-contracts.yml) · [CI 실행](https://github.com/blackvrice/GraphicsUI/actions/runs/45309718381) · [CI 결과 기록](../../benchmarks/results/phase3/2026-11-24/gxml-compiler-ci-01.json)
