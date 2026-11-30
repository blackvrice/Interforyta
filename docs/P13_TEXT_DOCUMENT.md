# P13-02 — 버전형 TextDocument 및 행/그래핌 인덱스

## 구현 범위

P13-01 비교에서 선정된 **병합 벡터 Piece Table**을 제품 `GraphicsUI::Core` 계층의 버전형 UTF-8 문서 엔진으로 구현했다.

- 공개 헤더: [text_document.hpp](../include/graphics-ui/core/text_document.hpp)
- 구현: [text_document.cpp](../src/core/text_document.cpp)
- 단위·속성 기반 테스트: [core_text_document_tests.cpp](../tests/core_text_document_tests.cpp)
- 설치 Core 소비자 검증: [core-consumer/main.cpp](../tests/core-consumer/main.cpp)

## 핵심 계약

1. **선정 자료구조 및 불변 청크 저장소**
   - `original` 불변 청크와 재할당 없는 고정 용량 `added` 청크(기본 64 KiB 이상), 병합(coalescing) `Piece` 벡터로 구성한다.
   - 모든 내부 저장소·행 인덱스·Undo/Redo 이력·스냅샷 상태는 `TextDocumentOptions::memory`(`std::pmr::memory_resource*`)를 통해 할당·계측한다.
   - `compact()`는 현재 문서 본문을 단일 `original` 청크로 평탄화하고 추가 청크를 회수하며, 기존 개정 번호·Undo/Redo 이력·이미 발급된 `TextDocumentSnapshot`을 모두 유지한다.
2. **행 인덱스 및 UTF-8 그래핌 경계**
   - `\r\n`, `\n`, `\r` 개행을 모두 지원하며, 편집 시 경계 1바이트 문맥(`[scan_begin, scan_end)`)만 증분 스캔해 `line_starts_`를 갱신한다(`\r\n` 분할·병합 포함).
   - UAX #29 GB3/GB4/GB5에 따라 그래핌 클러스터는 개행을 넘지 않으므로, `lineBoundaries()`, `snapToGraphemeBoundary()`, `previousGraphemeBoundary()`, `nextGraphemeBoundary()`, `positionAtByte()`, `byteAtLineColumn()`은 해당 행 범위만 디코딩해 전체 문서 스캔 없이 `textBoundaries(fullText())`와 동일한 경계를 반환한다.
   - `TextDocumentEditOptions::require_grapheme_boundaries`를 켜면 결합 문자·ZWJ 이모지·CRLF 내부 경계의 편집을 거부한다.
3. **개정 검증·원자적 다중 편집·OOM 롤백**
   - 모든 편집·Undo·Redo는 `expected_revision`을 요구하며 불일치 시 상태 변경 없이 `ErrorCode::stale_handle`을 반환한다.
   - `applyEdits()`는 겹침·중복 삽입·잘못된 UTF-8·스칼라/그래핌 경계 위반을 사전 검증하고, 커밋에 필요한 청크·벡터·스텝 메모리를 모두 사전 확보한 뒤 noexcept로 커밋한다. 메모리 부족 시 `ErrorCode::out_of_memory`를 반환하며 문서·개정·행 인덱스·이력을 완전히 원복한다.
   - 성공 결과 `TextDocumentEditResult`는 개정 번호와 변경 행 범위(`[first_changed_line, old_end_line)` → `[first_changed_line, new_end_line)`)를 반환한다.
4. **불변 스냅샷 및 제한된 그룹 Undo/Redo**
   - `snapshot()`은 동일 개정 내에서 `std::shared_ptr<const State>`를 O(1) 공유하며, 이후 문서 편집·압축과 무관하게 해당 개정의 본문·행·그래핌을 안전하게 읽을 수 있다.
   - 중첩 가능한 `beginUndoGroup()`/`endUndoGroup()`, `merge_with_previous`, `breakUndoGroup()`을 지원한다. 열린 그룹 중 `undo()`/`redo()` 호출은 `ErrorCode::busy`를 반환한다.
   - `max_undo_groups`와 `max_history_bytes` 상한을 초과하면 가장 오래된 그룹부터 축출하며, 단일 편집이 `max_history_bytes`를 초과하는 경우 편집은 성공시키고 해당 이력 그룹만 안전하게 드롭한다.

## 검증 결과 (2026-11-29)

| 환경 | 대상 | 결과 |
|---|---|---|
| Windows 11 MSVC 19.44 Release (`/W4 /permissive-`) | `core_*` 전체 CTest (`core_text_document_contracts`, `core_text_contracts` 포함) | **35/35 PASS** (신규 파일 경고 0) |
| Windows 11 MSVC 19.44 Release | `--install --component Core` + 독립 `tests/core-consumer` | **1/1 PASS** |
| Linux Ubuntu 24.04 Docker GCC 13.3 Release (`-O2 -Wall -Wextra -Wpedantic`) | `core_text_contracts`, `core_text_document_contracts` | **2/2 PASS** (신규 파일 경고 0) |
| Linux Ubuntu 24.04 Docker GCC 13.3 Release | `--install --component Core` + 독립 `tests/core-consumer` | **1/1 PASS** |
| Linux Ubuntu 24.04 Docker GCC 13.3 ASan+UBSan+LSan | `core_text_contracts`, `core_text_document_contracts` | **2/2 PASS** (메모리 오류·UB·누수 0) |

검증 항목 요약:
- 빈 문서, 잘못된 UTF-8/null allocator 거부, `\n`/`\r\n`/`\r` 분할·병합
- 한글·결합문자·ZWJ 가족 이모지·국기·CRLF 그래핌 경계 및 좌표 변환(`positionAtByte`, `byteAtLineColumn`)
- `stale_handle` 거부, 비정렬 다중 편집 원자성, 겹침·부분 오류 전체 거부
- 과거 스냅샷 불변성(64 KiB 청크 경계 초과 삽입 및 `compact()` 이후 포함)
- 중첩 Undo 그룹, `merge_with_previous`, `breakUndoGroup`, `max_undo_groups`/`max_history_bytes` 축출
- 결정적 OOM 주입(`TrackingMemoryResource`)을 통한 `create`/`applyEdits`/`snapshot`/`compact` 전 구간 롤백 및 종료 시 live bytes 0 확인
- 3개 고정 시드 × 500회(총 1,500회) 랜덤 Unicode 단일/다중 편집·Undo·Redo·Snapshot·Compact 차등 퍼징(독립 `std::string` oracle 대비 본문·전체 행 범위·변경 행 범위·전체 문서 그래핌 경계 일치 및 PMR 누수 0)

## 한계 및 후속

- `pieces_` 탐색과 `line_starts_` 벡터 이동은 각각 O(piece count), O(line count)이다. 장시간 대량 편집 시 `compact()`로 piece/add storage를 회수할 수 있으며, 초대형 문서의 편집기 제어·구문 파싱·LSP 통합 부하는 `P13-03`, `P13-05`, `P13-07`, `P18-06`에서 실제 워크로드로 측정·최적화한다.
