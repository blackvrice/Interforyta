# P14-11: Core DocumentSession 외부 호스트 마운트 및 혼합 C++/GXML 트리 수명 계약

## 1. 목적 및 경계

- **작업 ID:** `P14-11` (원본 `P14-03` `DocumentSession host mount`의 OS·GPU 독립 Core 계층 분리 계약)
- **범위:**
  - `GraphicsUI::Core`의 `DocumentSession`이 기존 독립 모드(`DocumentSession::create`)를 100% 유지하면서, 외부 호스트 `ComponentTree`/`InputDispatcher`/`StateStore`(예: `ApplicationHost` 창 컨텍스트 및 C++ Builder 호스트 트리)에 직접 마운트·언마운트될 수 있도록 `DocumentMountTarget`, `DocumentSession::mount()`, `unmount()`, `isMounted()`, `isExternalHost()`, `hostParent()` 추가 (`include/graphics-ui/core/document.hpp`, `src/core/document.cpp`).
  - 원본 `P14-03`은 `P11-11` 네이티브 호스트 및 `P14-01` 통합 수용 기준을 보존한 채 `planned` 상태를 유지하고 `P14-11`을 선행 조건으로 연결.

## 2. 구현 요약

- **혼합 C++/GXML 마운트 및 동일 트리 identity 보존:**
  - `DocumentMountTarget::parent` 지정 시 기존 호스트 스냅샷의 모든 노드(`parent_index`, `type`, `key`, `visible`)를 보존한 채 지정된 호스트 부모 핸들 아래에 문서 서브트리를 병합 커밋한다. 기존 C++ 호스트 노드들의 `ComponentHandle` identity가 그대로 유지된다.
  - 세션별 32비트 네임스페이스 키(`mount_key` 또는 자동 할당)로 `ComponentKey` 공간을 분리하여 동일 부모 또는 중첩 마운트 간 키 충돌을 방지한다.
  - `parent` 미지정 루트 마운트는 비어 있는 호스트 트리에서만 허용하여 기존 호스트 노드를 실수로 덮어쓰지 않도록 보호한다.
- **트랜잭션 롤백 및 수명 관리:**
  - `setup(*store)` 실패나 바인딩/커맨드 검증 실패 시 등록된 입력 핸들러를 제거하고 호스트 트리를 이전 스냅샷 토폴로지로 원자적으로 롤백한다.
  - `unmount()`(및 외부 호스트 세션 소멸자)는 등록된 입력 핸들러를 해제하고 호스트 트리에서 세션 루트와 그 자손(중첩 마운트 포함)만 제거해 커밋한다. 나머지 C++ 호스트 노드의 identity는 보존되며, 제거된 세션 노드의 포커스·포인터 캡처는 `ComponentTree` unmount 알림을 통해 `InputDispatcher`에서 자동 정리된다.
  - 언마운트되었거나 외부에서 부모/세션 노드가 제거된 세션에 대한 `render()`/`pointer()`/`key()`/`editText()`/`find()`/`unmount()` 호출은 `ErrorCode::stale_handle`로 거부되고, 소유 UI 스레드 외 접근은 `ErrorCode::wrong_thread`로 거부된다.

## 3. 검증 증거 (2026-11-30)

| 환경 | 명령 / 대상 | 결과 |
| --- | --- | --- |
| Windows MSVC 19.44 Release (`out/p13-02-win`) | `ctest --test-dir out/p13-02-win --output-on-failure -R "^(core_\|gxml_schema_extension_contracts$\|gxml_templates_resources_contracts$)"` | **54/54 PASS** (`core_document_mount_contracts`, `core_document_schema_contracts` 포함) |
| Windows MSVC 19.44 설치 소비자 (`out/p14-11-win-install` → `out/p14-11-win-consumer`) | `find_package(GraphicsUI)` + `core_consumer.exe` (외부 호스트 `DocumentSession::mount`/`unmount` 스모크 포함) | **1/1 PASS** |
| Linux Docker GCC 13.3.0 Release (`-O2 -j4`, `--network none`) | `ctest -R "^(core_document_mount_contracts\|core_document_schema_contracts)$"` + 설치 `core_consumer` | **2/2 PASS + 소비자 1/1 PASS** (새 코드 경고 0) |
| Linux Docker GCC 13.3.0 ASan+UBSan+LSan (`-O0 -g -j2`, `--network none`) | `ctest -R "^(core_document_mount_contracts\|core_document_schema_contracts)$"` | **2/2 PASS** (누수·UB 0) |

## 4. 한계 및 후속 (`P14-03`)

- 본 작업은 헤드리스/포터블 `GraphicsUI::Core` `DocumentSession` 호스트 마운트 계약에 한정된다.
- 실제 OS 네이티브 윈도우 호스트(`P11-11`) 및 전체 갤러리(`P14-01`)에서의 혼합 마운트 통합 검증은 `P14-03`의 잔여 수용 기준으로 유지된다.
