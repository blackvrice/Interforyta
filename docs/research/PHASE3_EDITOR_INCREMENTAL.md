# Phase 3 Editor Shell 증분 변경 비교

P3-01과 P3-06의 `p3-editor-incremental-v1`에서 같은 Inspector 텍스트와 Viewport 위치·크기를 XML과 typed C++ 소스에서 바꿨다. 각 경로는 편집 6회와 원본 복원 6회를 실행했다. Windows x64 MSVC 19.44 Release의 동일 빌드 폴더를 사용하고 라운드마다 실행 순서를 교대했다. 새로 실행한 같은 Preview 프로그램이 `Camera` 선택 뒤 반환한 노드·paint 기록을 비교했다. 준비 실행까지 포함해 26프레임이 독립 기대값과 일치했다. [등록 편집](../../fixtures/phase3-designer.json) · [측정과 원자료 해시](../../benchmarks/results/phase3/2026-11-23/editor-incremental-01/summary.json)

| 변경 경로 | 저장 완료부터 Preview 기록 반환까지 중앙값 (최소–최대) | 경로 안에서 수행한 작업의 중앙값 |
|---|---:|---:|
| XML 편집 | 22.63 ms (15.85–26.50) | XML 읽기·DSL 변환·저장 2.28 ms |
| XML 복원 | 22.43 ms (18.64–26.70) | XML 읽기·DSL 변환·저장 2.16 ms |
| C++ 편집 | 1,387.90 ms (1,346.47–1,520.41) | 증분 빌드 1,355.50 ms |
| C++ 복원 | 1,427.52 ms (1,312.57–1,627.85) | 증분 빌드 1,397.63 ms |

C++ Editor 문서 정의를 별도 컴파일 단위로 분리했다. 매 C++ 편집·복원에서 Ninja는 문서 오브젝트 한 개를 컴파일하고 실험용 정적 라이브러리와 두 호스트 실행 파일을 다시 링크했다. 두 호스트의 오브젝트와 공유 입력 생성 파일이 유지됨을 SHA-256과 파일 시각으로 확인했다. XML 편집·복원 직후 수행한 빌드 검사 12회와 준비·종료 대조 2회는 빌드할 작업이 없었다. XML 경과의 종료점은 이 검사 전에 기록했다. [C++ 문서 정의](../../prototypes/phase3-markup/editor_document.cpp) · [Ninja와 Preview 실행 기록](../../benchmarks/results/phase3/2026-11-23/editor-incremental-01/receipts.json)

저장 완료부터 기록 반환까지의 값은 새 Preview 프로세스의 시작·출력·종료를 포함한다. 프로세스 내부에서 환경 구성부터 `Camera` 프레임 준비까지 걸린 편집 중앙값은 XML 2.70 ms, C++ 0.077 ms였다. 해당 시계는 프레임 복사와 직렬화 전에 끝난다. 측정 범위는 화면을 열지 않는 고정 Editor Shell 및 두 호스트의 단일 Release 구성이다. 상주 Preview 갱신, 실제 표시, GPU, 장시간 분포와 전체 후보의 비교 점수에는 추가 자료가 필요하다.

후속 중첩 Inspector 실험은 두 인스턴스의 공유 스타일 전파, 오류 진단·복구와 빌드 영향을 검증했다. P3-01은 후보 공통 적용, P3-06은 테마·에셋과 IDE·소비자 어댑터 검증이 남아 있다. G3는 **BLOCKED**다. [중첩 Editor 실행](PHASE3_NESTED_EDITOR_STYLE.md) · [작업별 현황](../ROADMAP_STATUS.md#p3-01)

## 재현

MSVC x64 개발자 셸에서 실행한다. 작업 도구는 `out` 아래의 새 소스 사본만 수정하고, 실행 종료 시 원본 작업 트리와 복원된 사본의 해시를 검증한다. `--output`에는 별도의 새 폴더를 지정한다.

```powershell
python tools/run_phase3_editor_incremental.py --workspace out/phase3-editor-work-new --output out/phase3-editor-results-new --ninja (Get-Command ninja).Source
```

별도로 `BUILD_TESTING=ON` 빌드에서 마크업·Designer·평가·DSL·진단 CTest 7개가 모두 통과했다.
