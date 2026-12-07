# GraphicsUI 순수 C11 (`.c`) GUI 소비자 예제 (`P34-03`)

이 예제는 C++ 소스 없이 **순수 C11 (`main.c`, MSVC `/std:c11`, GCC/Clang `-std=c11`)** 과 설치된 `GraphicsUI::Core` 패키지의 `<graphics-ui/c_api/graphics_ui_c.h>` 만으로 애플리케이션·창·컨트롤·이벤트·GXML/GCSS·테마 전환·정상 종료를 수행하는 독립 `find_package` 소비자다.

## 독립 빌드 및 실행 방법

```sh
cmake -S examples/c11-consumer -B out/c11-consumer-build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=out/p19-10-install
cmake --build out/c11-consumer-build
ctest --test-dir out/c11-consumer-build --output-on-failure -V
```
