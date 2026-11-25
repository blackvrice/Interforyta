# P5-09 GXML AOT·배포 후보

같은 GXML·GCSS·모델을 네 산출물로 생성하고 같은 C++ 호스트의 `DocumentSession`에서 실행한다. 호스트는 등록 필드와 명령을 제공한다. 상태 계산, 입력 배분, cascade, 배치, 그리기 명령은 네 후보 모두 Core에서 처리한다.

| 후보 | 생성 | 호스트 진입점 |
|---|---|---|
| C++ | `--compile-core`로 `.hpp` 생성 | 생성 함수가 `Document`를 만든다. 실행 파일에 UI를 포함한다. |
| Binary UI | `--compile-ir`로 `.guir` 생성 | `loadDocumentIr()`가 버전형 레코드와 원본 정보를 읽는다. |
| Bytecode | `--compile-bytecode`로 `.guib` 생성 | `loadDocumentBytecode()`가 문서 구성 명령을 순서대로 실행한다. |
| Hybrid | `--compile-hybrid-header`로 `.hpp`, `--compile-hybrid-data`로 `.guih` 생성 | `loadDocumentHybrid()`가 컴파일된 토폴로지와 외부 스타일·바인딩·리소스를 조합한다. |

각 생성 모드는 `--markup`, 선택적인 `--style`·`--model`, `--output`을 받는다. `--cache-dir`는 호출자가 관리하는 로컬 빌드 캐시다. 키에는 모드, Python 버전, 도구 파일 SHA-256, 입력 역할·파일명·내용 SHA-256을 반영한다. 저장 항목의 해시를 검증한 뒤 같은 바이트와 수정 시각을 보존한다. 손상 항목은 유효한 입력에서 다시 생성하며, 진단이 발생한 실행은 이전 출력에 영향을 주지 않는다.

## Bytecode와 Hybrid 파일 계약

`.guib`와 `.guih`는 각각 `GUIBC`와 `GUIHY`로 시작한다. 뒤의 CRLF·SUB, 버전·스키마·길이, 페이로드 SHA-256의 위치와 코드는 `.guir`와 같다. 로더는 진입점에 맞는 매직과 전체 파일 경계를 확인한다. [원본 및 공통 레코드 계약](GXML_DOCUMENT_IR.md#파일-계약)

Bytecode 페이로드는 `u16` 개수의 문자열 풀로 시작한다. 각 문자열은 `u32` 바이트 길이와 UTF-8 데이터다. 명령의 모든 문자열 피연산자는 풀의 `u16` 인덱스를 사용한다. 원본, 필드, 명령, 리소스, 노드, 규칙의 레코드 앞에 각 `u8` opcode 1–6이 붙으며 문서 끝 opcode는 0이다. 수와 선언 순서는 공통 레코드 계약을 따른다. 실행기는 문서를 앞에서부터 한 번 구성하고 종결 명령에서 끝난다. 호스트 함수는 문서 마운트 후 등록한 이벤트로 호출한다.

Hybrid는 노드 레코드에서 ID·부모·타입·클래스·템플릿 ID·가로 배치·열 수를 C++ 토폴로지에 둔다. 페이로드의 노드 수 앞에는 정규화된 토폴로지 SHA-256이 들어간다. 이 지문은 `u16` 노드 수와 각 노드의 공통 형식 토폴로지 바이트에서 생성한다. 생성 헤더와 데이터의 지문이 다르면 로드를 거부한다. 스타일이나 바인딩 변경으로 토폴로지가 같으면 기존 실행 파일에 새 외부 파일을 전달할 수 있다. ID·부모·타입을 바꾸면 헤더와 데이터를 다시 생성한다.

세 데이터 후보는 동일한 레코드 검증, 크기 및 깊이 한도, 원본 범위와 안정 노드 ID 규칙을 사용한다. Bytecode와 Hybrid의 버전은 비교용 0.3 후보로 다룬다. 제품 포맷 버전 갱신과 OS 패키지 수용은 P10-08에서 평가한다.

## CMake와 재현

```powershell
cmake -S . -B out/aot-contracts -DGUI_BUILD_GXML_STUDY=ON -DBUILD_TESTING=ON
cmake --build out/aot-contracts --config Release --target gui_gxml_aot
ctest --test-dir out/aot-contracts -C Release -R '^gxml_aot_contracts$' --no-tests=error --output-on-failure
cmake --install out/aot-contracts --config Release --component Core --prefix out/aot-core
python tools/gxml_aot_study.py --prefix out/aot-core --output out/aot-study --repeats 4
```

측정 실행은 활성 C++ 도구 환경에서 Ninja Multi-Config를 사용한다. Ninja 경로가 PATH에 없으면 `--ninja <ninja.exe>`로 전달한다. 설치 Core를 고정하고 후보·문서별로 독립 CMake 프로젝트를 새로 구성한다. 단일 작업 기준 첫 빌드, 입력 무변경 빌드, 버튼 눌림 색상 변경, 원본 복구를 기록한다. 스타일 변경 뒤 수정한 화면의 그리기 결과와 실행 파일·Hybrid 헤더의 수정 시각도 대조한다.

Settings 10개 노드와 같은 구조를 템플릿으로 확장한 500개 노드를 사용한다. 각각 포커스, 이름 삭제, 한글·이모지 편집, 비활성·눌림·저장, 폭 축소를 포함한 7프레임에서 배치·Mock 그리기·Save 횟수를 비교한다. 로드 실행과 반복 실행은 후보 시작 순서를 회전한다. 반복 측정은 프로그램 내부의 단조 시계로 문서 구성, 마운트, 첫 프레임, 6개 입력·프레임 구간을 분리한다. 프로세스 단위 시작·로드, CPU 시간, Windows 최대 working set, 배포 파일 바이트 수도 저장한다. 반복은 같은 파일 바이트를 메모리에서 재사용한다.

파일 읽기와 프로세스 시작은 OS 캐시가 가동된 환경에서 관찰한다. 전경 창, 실제 표시 지연, GPU, 500개 초과 노드와 여러 OS에서의 비용은 후속 측정 범위다.

## 측정 결과

2026-11-26 Windows x64, Intel Core i7-14700K, MSVC 19.44, Ninja Multi-Config Release에서 측정했다. 설치 패키지를 링크한 8개 독립 빌드에서 원본과 스타일 수정본 각각의 7프레임 기록이 네 후보에서 일치했다. 프로세스 순서를 4회 회전해 런타임 32개 프로세스에서 3,072개 반복 표본을 수집했다. Release 79/79, AddressSanitizer 7/7, 설치 Core 기본·파일 소비자 2/2가 통과했다. [검증 목록과 지문](../benchmarks/results/phase5/2026-11-26/gxml-aot-deployment-01/manifest.json)

| 500개 노드 | 최초 빌드 | 스타일 증분 빌드 | 외부 파일 | 실행 파일 | 문서 구성 중앙값 | 입력·렌더 중앙값 |
|---|---:|---:|---:|---:|---:|---:|
| C++ | 5.02초 | 4.93초 | 0 B | 691,712 B | 101.9 µs | 2.746 ms |
| Binary UI | 2.30초 | 0.27초 | 31,079 B | 328,704 B | 229.5 µs | 2.751 ms |
| Bytecode | 2.32초 | 0.27초 | 28,370 B | 328,704 B | 218.2 µs | 2.735 ms |
| Hybrid | 10.29초 | 0.46초 | 13,829 B | 456,192 B | 219.8 µs | 2.730 ms |

10개 노드에서 C++ 스타일 증분 빌드는 2.66초, 데이터 후보는 0.26~0.46초였다. 두 규모 모두 데이터 후보는 실행 파일을 재사용했고 Hybrid 헤더의 수정 시각도 같았다. 원본 복구에서 CMake 생성기가 콘텐츠 캐시 적중을 확인했다. Bytecode의 500개 노드 외부 파일은 Binary UI보다 8.7% 작았고 Hybrid는 외부 파일이 가장 작았다. 500개 노드의 문서 구성이 가장 짧은 후보는 C++이었으며 입력·렌더 구간 중앙값은 네 후보에서 2.73~2.75 ms였다. [빌드와 캐시 원자료](../benchmarks/results/phase5/2026-11-26/gxml-aot-deployment-01/builds.json) · [런타임 요약](../benchmarks/results/phase5/2026-11-26/gxml-aot-deployment-01/summary.json)

첫 빌드 시간은 후보별 단일 관찰값이다. 런타임의 중앙값·P95·프로세스 최대 working set은 원자료에 기록했다. 이번 비교는 배포 기본값을 결정할 때 사용할 Windows Core 근거다. 실제 플랫폼과 제품 부하의 수용은 P10-08에서 확인한다.
