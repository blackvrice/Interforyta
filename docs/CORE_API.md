# GraphicsUI Core 공개 계약

P4-01은 SDK 없이 빌드하고 설치할 수 있는 정적 C++23 Core를 제공한다. 공개 네임스페이스는 `graphics_ui::core`, 헤더는 `graphics-ui/core/core.hpp`, CMake 패키지와 대상은 `GraphicsUI`와 `GraphicsUI::Core`다. 개발 스냅샷 `0.0.1`에 맞춰 생성 헤더와 설치 패키지의 버전을 동일한 CMake 프로젝트 버전으로 관리한다. 배포 소비자는 정확한 버전을 선택한다. [CMake 버전 파일 계약](https://cmake.org/cmake/help/latest/module/CMakePackageConfigHelpers.html)

```cmake
find_package(GraphicsUI 0.0.1 EXACT CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE GraphicsUI::Core)
```

```cpp
#include <graphics-ui/core/core.hpp>

int main() {
    auto bytes = graphics_ui::core::ByteBuffer::create(128);
    if (!bytes) return 1;
    bytes->bytes().front() = std::byte{42};
}
```

## 오류·메모리와 소유권

- `Result<T>`는 `std::expected<T, ErrorCode>`다. 0바이트나 2의 거듭제곱이 아닌 정렬은 `invalid_argument`로 돌려주고 자원을 호출하지 않는다. 할당 중 `std::bad_alloc`은 `out_of_memory`로 변환한다. 사용자 자원의 다른 예외는 원래 타입으로 전달한다.
- `ByteBuffer::create`는 기본적으로 `std::pmr::new_delete_resource()`를 사용하고, 성공한 바이트를 0으로 초기화한다. 선택 자원은 빌린 참조이며 모든 버퍼보다 오래 살아야 한다. 기본 정렬은 `alignof(std::max_align_t)`이다.
- 버퍼는 복사를 금지하고 이동으로 단독 소유권을 전달한다. 이동된 객체는 비어 있다. 이동 대입은 받는 객체의 이전 할당을 먼저 해제한다. 반환한 span은 바이트를 빌린다. 해당 소유 할당이 해제되면 span도 만료된다. 소멸과 이동은 예외를 던지지 않으며 해제는 원래 자원·크기·정렬을 사용한다. 자원의 동시 사용 제한을 따른다. [C++ memory_resource 계약](https://eel.is/c++draft/mem.res.private)

공개 헤더와 설치 export의 의존성은 표준 C++와 이 패키지다. `GraphicsUIResearch`와 `GraphicsUI::Research`는 기존 연구 패키지·대상으로 유지한다. Core 스냅샷에는 창·렌더러·컴포넌트 기능이나 안정 ABI 약속이 포함되지 않는다. [Phase 4 후속 작업](ROADMAP.md#9-phase-4--graphicsui-core)

## 설치 및 검증

```powershell
$b = 'out/core-repro'
$prefix = Join-Path (Get-Location) 'out/core-prefix'
cmake -S . -B $b -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build $b --config Release --target gui_core_contract_tests
ctest --test-dir $b -C Release -R '^core_contracts$' --no-tests=error --output-on-failure
cmake --install $b --config Release --component Core --prefix $prefix
cmake -S tests/core-consumer -B out/core-consumer-repro -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$prefix"
cmake --build out/core-consumer-repro --config Release
ctest --test-dir out/core-consumer-repro -C Release --no-tests=error --output-on-failure
```

Windows x64 MSVC 19.44에서 선택 Release 회귀 8개와 ASan Core 1개가 통과했다. Core 전용 설치 파일 7개를 공백이 있는 새 경로로 옮겨 외부 `find_package` 소비자를 빌드·실행했다. 설치된 0.0.1에 대한 0.0.2 정확 버전 요청은 구성에서 거부됐다. Research 전용 설치와 기존 소비자도 별도로 실행했다. [Windows 검증 인덱스](../benchmarks/results/phase4/2026-11-24/core-contract-01/summary.json) · [멀티플랫폼 CI 구성](../.github/workflows/core-contracts.yml)

구현 커밋 `e2f7a70`에서 Windows Server 2022, Ubuntu 24.04, macOS 15의 Core 계약·설치 소비자 검사와 GXML·GCSS 회귀가 모두 통과했다. Windows 기본 배포 구성 `BUILD_TESTING=OFF`의 Release 빌드와 Core·Research 전체 설치도 확인했다. [Core CI 실행](https://github.com/blackvrice/GraphicsUI/actions/runs/45314029486) · [GXML·GCSS CI 실행](https://github.com/blackvrice/GraphicsUI/actions/runs/45314029505)

## Phase 4 착수 결정

2026-11-24 사용자 지시에 따라 Phase 4 개발의 선행 승인 상태를 완료하고 P4-01에 착수했다. 기준선 작성과 착수 결정은 P3-08에 기록한다. G3의 기술 검증에는 실제 표시·IME·접근성·통합 성능·IDE/Preview의 미확보 근거가 남아 있고, 관련 작업의 실행 상태는 그대로 관리한다. [작업 상태](ROADMAP_STATUS.md#phase4-entry) · [남은 게이트 증거](PHASE3_DESIGN_BASELINE_DRAFT.md#g3-판정과-남은-검증)
