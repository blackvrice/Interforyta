# P8-06 UI 스냅샷 회귀와 카운터 실습

설치된 `GraphicsUI::Core`로 작은 카운터를 빌드하고, 실제 클릭으로 상태를 변경한 뒤 줄 단위 스냅샷으로 결과를 검증한다. 실습은 초기 `0`, Increment 클릭 뒤 `1`, 좁은 폭에서 `1`을 유지하는 세 프레임을 기록한다. 폭 224에서는 버튼이 160 논리 단위로 보이고, 폭 128에서는 104로 줄어든다. [실습 안내](../examples/headless/learning/README.md) · [카운터 코드](../examples/headless/learning/counter.cpp)

## 설치해서 시작하기

```powershell
$prefix = Join-Path $PWD out/core-sdk
cmake -S . -B out/core-build -DCMAKE_BUILD_TYPE=Release
cmake --build out/core-build --config Release --target GraphicsUICore
cmake --install out/core-build --config Release --component Core --prefix $prefix
cmake --install out/core-build --config Release --component CoreExamples --prefix $prefix
cmake -E copy_directory "$prefix/share/GraphicsUI/examples/snapshot" out/counter-example
cmake -S out/counter-example -B out/counter-build -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$prefix"
cmake --build out/counter-build --config Release
ctest --test-dir out/counter-build -C Release --no-tests=error --output-on-failure
```

예제 폴더에는 CMake 프로젝트, 카운터 코드, 실습 안내, 스냅샷 비교 도구와 기준 파일이 들어 있다. `find_package(GraphicsUI 0.0.1 EXACT CONFIG REQUIRED)`가 설치한 Core를 찾는다. 기본 설치 데이터 디렉터리는 `share`다.

## 실패에서 변경 위치 찾기

Hello World, Settings, 카운터의 스냅샷 검사는 프로그램을 각각 두 번 실행한다. 둘의 출력과 기준 파일을 비교하고 첫 차이의 줄 번호·기대값·실제값을 보여 준다. CMake는 생성 파일 두 개를 빌드 디렉터리에 둔다. 비교는 Windows의 CRLF와 LF를 동일하게 처리하고 나머지 문자와 줄은 그대로 비교한다.

카운터의 `counter_caption`을 `Count: `에서 `Total: `로 바꾸고 다시 빌드한다. 기존 기준을 사용하면 CTest는 4번째 줄에 `Count: 0`과 `Total: 0`을 표시한다. `counter-Release.actual.txt`에서 나머지 두 캡션과 보존된 상태·좌표·클립을 확인한 뒤 의도한 변경분을 기준에 반영할 수 있다.

## 변경 시간 재측정

실행기는 설치 예제를 라운드마다 새 폴더에 복사해 사전 빌드한다. 이어 캡션 수정, 증분 빌드, 이전 기준 실패 확인, 내용 대조, 새 기준 통과를 기록하고 소스와 기준의 원래 바이트를 복구한다. 시간은 자동화가 코드 변경을 시작해서 갱신된 기준을 통과하기까지이다. 사람의 학습 시간과 화면의 실제 표시 지연은 별도 범위다.

```powershell
python tools/run_snapshot_learning.py --example "$prefix/share/GraphicsUI/examples/snapshot" --prefix $prefix --work out/counter-edit-run --rounds 4
```

Windows x64 MSVC 19.44의 Release 설치로 4회 실행했다. 캡션 수정부터 새 기준 통과까지 중앙값은 **2.029초**, 범위는 1.943~2.094초였다. 증분 빌드 중앙값은 1.737초였고, 기존 기준의 차이를 찾는 CTest 호출은 0.144초였다. 네 라운드 모두 세 캡션 줄만 바뀌었고 복구 결과는 기존 기준과 일치했다.

Core Release 67개, 설치 소비자 1개, 설치 Core를 사용하는 예제 20개, 설치본에서 복사한 독립 카운터 1개, AddressSanitizer 5개가 통과했다. 두 실행의 출력이 서로 달라지는 경우와 기준 파일을 생성 경로로 지정한 경우도 거부했다. [실행 기록과 단계별 원자료](../benchmarks/results/phase8/2026-11-25/snapshot-learning-01/summary.json)
