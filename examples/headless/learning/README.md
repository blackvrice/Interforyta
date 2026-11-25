# 카운터 스냅샷 실습

`GraphicsUI::Core`의 공개 API로 버튼을 마운트하고 실제 hit-test와 포인터 이벤트를 연결한다. `StateStore`의 값 `0`을 클릭으로 `1`로 바꾸고, 폭을 224에서 128로 줄여도 값이 유지되는지 확인한다. 스냅샷은 세 프레임의 상태·논리 좌표·색·텍스트·클립을 기록한다.

## 설치 패키지에서 빌드

GraphicsUI 0.0.1의 `Core`와 `CoreExamples` 설치 경로를 `$prefix`에 지정한다. 설치된 이 폴더를 쓰기 가능한 경로에 복사한 뒤 그 폴더에서 실행한다. CMake 3.25 이상과 C++23 컴파일러를 사용한다.

```powershell
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$prefix"
cmake --build build --config Release
ctest --test-dir build -C Release --no-tests=error --output-on-failure
```

## 첫 변경과 회귀 확인

1. `counter.cpp`의 `counter_caption`을 `Count: `에서 `Total: `로 바꾼다. 다시 빌드하고 CTest를 실행한다. 테스트는 `counter.txt`의 첫 번째 값 차이와 두 줄의 내용을 보여 준다.
2. `build/counter-Release.actual.txt`를 `counter.txt`와 비교한다. 세 프레임에서 캡션만 바뀌고 클릭 결과, 좁은 배치, 클립은 기존 기준과 같은지 확인한다.
3. 의도한 변경이면 생성된 스냅샷을 `counter.txt`에 반영하고 다시 검사한다. 새 기준이 두 번의 독립 실행과 일치해야 통과한다.

`counter.cpp`에서 `ComponentTree`는 마운트 세대를 제공하고, `InputDispatcher`와 `Button`은 포인터 입력을 상태 쓰기로 연결한다. `measureLayout()`과 `arrangeLayout()`은 배치 및 hit-test 좌표를 계산한다. `buildDisplayList()`와 `MockRenderer`는 논리 그리기 명령을 기록한다. 테스트는 이 기록을 논리 좌표에서 검증하며 화면에 나타난 GPU 픽셀은 별도 렌더 검사의 범위다.
