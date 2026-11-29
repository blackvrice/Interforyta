# GraphicsUI 텍스트 처리 기준

## 편집과 렌더링의 좌표

| 단위 | 사용 경계 |
|---|---|
| UTF-8 바이트 | 원문 저장, 부분 범위와 오류 경계. UTF-8은 잘 구성된 Unicode 스칼라만 허용한다. |
| Unicode 스칼라 | UTF-8 디코딩, 스칼라 수 제한, UTF-16으로 가는 변환 경계. 보조 평면 스칼라는 UTF-16 코드 단위 두 개를 사용한다. |
| 확장 그래핌 | 캐럿의 논리 이동, 선택 끝점과 글자 단위 삭제의 기본 경계. Core는 Unicode 17.0.0의 UAX #29 기본 규칙을 고정한다. |
| 배치 클러스터와 글리프 | 글꼴별 shaping 결과의 글리프 인덱스, 이동 폭, 방향, 화면 위치. 히트 영역을 원문 UTF-8 범위와 연결하는 데 사용한다. |

원문은 입력된 바이트를 보존한다. `textBoundaries()`의 두 배열은 0부터 원문 바이트 길이까지 오름차순으로 저장되고, 빈 문자열은 양쪽이 `{0}`이다. 잘못 구성된 UTF-8은 `invalid_argument`를 반환한다. 한글 자모, 결합 부호, Indic 연결자, emoji ZWJ·국기와 CRLF는 고정된 표와 규칙으로 처리한다. 단일 행 `TextInput`의 줄바꿈·NUL 제한과 도메인별 스칼라 제한은 별도 계약이다. [Unicode UTF-8 정의](https://www.unicode.org/versions/Unicode17.0.0/core-spec/chapter-3/) · [UAX #29 리비전 47](https://www.unicode.org/reports/tr29/tr29-47.html)

P7-02의 논리 편집 범위는 확장 그래핌 경계에 맞춘다. 화면 히트와 양방향 텍스트의 시각적 이동은 글꼴 배치의 선행·후행 위치를 원문 바이트로 바꾼 뒤 편집 경계와 결합한다. 외부 플랫폼의 UTF-16 코드 단위를 받는 경로에서는 서로게이트 쌍 경계도 확인한다. [DirectWrite 클러스터 정보](https://learn.microsoft.com/en-us/windows/win32/api/dwrite/ns-dwrite-dwrite_cluster_metrics) · [DirectWrite 글리프 매핑](https://learn.microsoft.com/en-us/windows/win32/api/dwrite/ns-dwrite-dwrite_glyph_run_description)

## 구현과 의존성 선택

| 구성 | 선택 및 근거 | 배포와 라이선스 |
|---|---|---|
| Core 그래핌 | 고정된 Unicode 속성 테이블과 C++ 분할. OS별 편집 경계를 동일하게 유지한다. 빌드와 설치에는 사전에 생성한 테이블을 사용한다. | [Unicode License v3](../third_party/unicode/17.0.0/license.txt). Core 설치 패키지에 라이선스를 포함한다. [데이터와 원본 해시](../third_party/unicode/17.0.0/SOURCES.json) |
| Windows shaping·글꼴 대체·래스터 | 기존 SDK 어댑터의 DirectWrite 유지. 시험한 한글·Indic·emoji에서 설치 시스템 글꼴 대체를 확인했고, 아랍어 혼합 문장에서 오른쪽에서 왼쪽으로 읽는 글리프 런을 확인했다. 폴백 결과와 글리프 ID는 OS와 설치 글꼴에 따라 달라질 수 있다. | Windows API와 시스템의 Segoe UI, Malgun Gothic, Nirmala UI, Segoe UI Emoji를 사용한다. 저장소와 설치 패키지는 글꼴 바이트를 배포하지 않는다. [시스템 글꼴 사용 FAQ](https://learn.microsoft.com/en-us/typography/fonts/font-faq) |
| Linux native grayscale glyph | 선택형 `GUI_ENABLE_LINUX_GLYPHS=ON`: PangoFT2 1.52.1의 font discovery·visual runs·bidi·ligature·native coverage raster를 SDK atlas에 연결한다. 색 글꼴은 명시적 거부한다. | pkg-config pangoft2≥1.50, 시스템 동적 라이브러리만 링크하고 Core는 독립. [P11-05 Linux 검증](P11_LINUX_GLYPH_PROVIDER.md) |
| 이식형 shaping 후보 | HarfBuzz 12.3.2는 지정한 글꼴의 OpenType shaping을 실행했다. 플랫폼 통합 시 스크립트 및 방향 분할과 글꼴 대체를 별도로 구성한다. | 시험 도구는 격리 실행한다. [공식 릴리스](https://github.com/harfbuzz/harfbuzz/releases/tag/12.3.2) · [HarfBuzz 역할](https://harfbuzz.github.io/what-harfbuzz-doesnt-do.html) · [Old MIT 고지](https://raw.githubusercontent.com/harfbuzz/harfbuzz/12.3.2/COPYING) |
| 이식형 래스터 후보 | 기존 고정 FreeType 2.13.3으로 HarfBuzz의 같은 글꼴 글리프 ID를 회색조로 래스터화했다. 이식형 렌더러 채택 시 폰트 검색·캐시·색 글꼴·플랫폼별 픽셀 검증이 필요하다. | Core export는 Windows·HarfBuzz·FreeType 링크 의존성 없이 유지한다. [FreeType FTL/GPL 선택](https://freetype.org/license.html) · [고정 FreeType 소스](../dependencies.lock.json) |

## 관측 결과

- Unicode 17 공식 분할 데이터의 766행에서 UTF-8 스칼라 및 그래핌 오프셋을 대조했다. UTF-8 오류, 빈 문자열, NUL과 CRLF, 결합 부호 32,768개, 지역 표시 8,193개도 검증했다. [공식 코퍼스](../third_party/unicode/17.0.0/GraphemeBreakTest.txt)
- Windows DirectWrite 진단 9개에서 글리프 ID, 배치 클러스터 길이, 방향과 실제 사용 글꼴을 기록했다. 분해형 한글 자모 `한`은 Core 그래핌 하나와 DirectWrite 클러스터 세 개였다. `👩‍💻`는 Core UTF-8 범위 11바이트, DirectWrite 범위 UTF-16 코드 단위 5개, Segoe UI Emoji의 글리프 하나였다. U+10FFFF는 누락 글리프 ID 0으로 관측됐다. SDK 어댑터의 누락 수는 글리프 0을 기준으로 집계한다. [DirectWrite 실행 원자료](../benchmarks/results/phase7/2026-11-25/core-text-pipeline-01/directwrite.jsonl)
- HarfBuzz 7회 실행에서 UTF-8 바이트 클러스터 인덱스를 확인했다. Segoe UI의 한글과 emoji ZWJ는 각각 누락 2개였다. Malgun Gothic과 Segoe UI Emoji를 명시적으로 선택한 뒤 각각 0개였으며 DirectWrite의 자동 대체 글꼴과 일치했다. FreeType의 회색조 표본은 라틴·결합 부호·아랍어의 세 경우에서 확인했다. 이 시험의 래스터 범위는 회색조이며, 양방향 문단·색 글꼴 이식 및 처리 비용은 후속 검증에 속한다. [후보 실행 원자료](../benchmarks/results/phase7/2026-11-25/core-text-pipeline-01/candidate.json)

- Linux PangoFT2의 별도 oracle에서 12프레임 총 368,640픽셀 모두 정확히 일치했다. 폴백·RTL·겹침·반투명·clip·캐시와 reset을 동일 GPU 경로에서 확인했다. 색 glyph·편집 cluster hit test 및 실제 IME/native desktop 검증은 후속 범위다. [원자료와 구현 계약](P11_LINUX_GLYPH_PROVIDER.md)

## 재현

Core 분할은 네트워크나 시스템 글꼴 없이 실행할 수 있다.

```powershell
$textBuild = 'out/core-text'
cmake -S . -B $textBuild -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release
cmake --build $textBuild --config Release --target gui_core_text_tests
ctest --test-dir $textBuild -C Release -R '^core_text_contracts$' --no-tests=error --output-on-failure
```

속성 테이블을 확인하려면 [원본 해시](../third_party/unicode/17.0.0/SOURCES.json)의 `GraphemeBreakProperty.txt`, `DerivedCoreProperties.txt`, `emoji-data.txt`를 한 입력 폴더에 둔 뒤 `python tools/generate_unicode_graphemes.py <입력 폴더> --check`를 실행한다. 새 Unicode 버전은 속성 데이터·공식 코퍼스·공개 버전을 함께 갱신한다.

Windows 진단은 `gui_win32_text_probe`를 명시적으로 빌드한 뒤 설치 글꼴이 있는 Windows에서 실행한다. 표준 출력은 UTF-8 JSONL이다. 후보 실험은 공식 HarfBuzz 12.3.2 Windows x64 배포본, `prototypes/text-pipeline`에서 `GUI_FREETYPE_SOURCE`로 지정한 깨끗한 고정 FreeType 체크아웃, Windows 시스템 글꼴 폴더를 사용한다. `python tools/probe_text_candidate.py --help`가 입력과 출력 경로를 보여 준다. [전체 검증 기록](../benchmarks/results/phase7/2026-11-25/core-text-pipeline-01/summary.json)
