# P2-12 목록 규모별 구간 계측 결과

실행일: **2026-11-16 · Asia/Seoul**. 구현 소스: `58cad7b`.
8·32·128개 row에서 Builder·DSL AST·DSL AOT의 같은 출력을 검증하고 구간별 비용을 기록했다.
전체 **CTest 34개·Python 189개**가 통과했다. 본 pilot은 **새 process27개·351 cycle·1,053 frame**이며,
warmup 제외 **270 cycle·810 frame**을 집계했다.
[규약·재현 명령](AUTHORING_SCALE_PROTOCOL.md) · [pilot 요약](../../benchmarks/results/authoring-prototypes/2026-11-16/scale-pilot-01/summary.json) ·
[출처·통계 감사](../../benchmarks/results/authoring-prototypes/2026-11-16/scale-audit-01.json)

## 계측 구현과 정확성

기존 `frame()`의 동작을 `prepare`와 `record_prepared`로 나눴다. 준비 전이나 모델이 바뀐 뒤의
오래된 결과를 기록하려 하면 거부하고, 기록은 caller가 소유하는 Frame 복사본을 반환한다.
기존 기준17/C1 18/동적14단계, callback 수명, native 진단·source mapping 회귀도 그대로 통과했다.

새 실행 파일은 매 cycle마다 N개 모델과 view/Session을 만들고 초기 frame을 생성한다.
마지막 ID의 실제 button으로 그 값만 1 증가한 frame, 모델을 바꾸지 않은 idle frame을 기록한다.
모든 row를 생성하며 900px viewport 밖의 row도 포함한다. 각 frame의 node는 2N+2,
paint는 4N+3이다. 가상화·보이는 목록 rendering 성능으로 해석하지 않는다.

각 process 첫 cycle의 3 frame 전체, 총 **81개 witness**를 oracle과 대조했다.
전체 cycle의 JSON bytes 길이·FNV-1a64, node/paint 개수, 실제 평가 경로와 종료 수명도 검증했다.
FNV는 오류 검사이고 출처는 source/exe/receipt SHA-256과 전체 witness로 따로 연결한다.
Builder는 cycle당 rebuild2회, idle 추가 rebuild0회, 생성/파괴 각각2N+2개·종료 live0이었다.
DSL AST는 frontend1/해석3, AOT는 frontend0/native3이었다.

## 구간의 의미

construct는 입력 생성과 모델/view/Session 구성, dispatch는 handle 조회·callback·모델 transaction
갱신이다. prepare는 Builder의 description/layout/reconcile이고 DSL은 평가/layout/node/paint 생성과
snapshot 설치까지다. record는 Builder의 node 복사·paint 생성, DSL의 Frame 복사다.
**prepare만으로 공통 layout 비용을 비교할 수 없으므로 아래는 prepare+record의 표본별 합계**다.
순수 layout 시간 `independent_layout_ms`는 null이다. serialize는 JSON 문자열 변환이며 파일 I/O는 제외한다.
teardown·fingerprint·witness 검사는 타이밍 밖이다. allocator·복사·구간 안의 snapshot 해제는 포함한다.

## 세 회차 관찰

각 process에서 warmup3 cycle을 제외한 sample10개로 중앙값을 구한 뒤 그 process 중앙값3개를
집계했다. 표의 단위는 **ms**다. 세 경로는 한 DSL 후보의 두 실행 대안을 포함한 두 작성 후보이며,
이 로컬 pilot은 프레임워크나 최종 아키텍처의 일반 순위가 아니다.

| row 수 | 경로 | 갱신 후 prepare+record | idle prepare+record | 갱신 후 serialize |
|---:|---|---:|---:|---:|
| 8 | Builder | 0.0193 | 0.0048 | 0.0636 |
| 8 | DSL AST | 0.0850 | 0.0852 | 0.0656 |
| 8 | DSL AOT | 0.0799 | 0.0803 | 0.0642 |
| 32 | Builder | 0.1042 | 0.0279 | 0.2549 |
| 32 | DSL AST | 0.6311 | 0.6332 | 0.2576 |
| 32 | DSL AOT | 0.6149 | 0.6130 | 0.2557 |
| 128 | Builder | 0.4504 | 0.1342 | 0.9981 |
| 128 | DSL AST | 6.9868 | 6.9522 | 1.0077 |
| 128 | DSL AOT | 6.9607 | 6.8827 | 1.0068 |

128개에서 construct 중앙값은 Builder0.0134, AST0.1684, AOT0.1105ms였다.
dispatch는 각각0.0052, 0.0379, 0.0366ms였다. 이 시간은 순수 값 대입이 아니라 ID 조회와
callback·모델 복사·검사를 포함한다. 모든 구간과 회차별 min/median/max는 아래 원시 자료에 보존했다.
[모든 cycle CSV](../../benchmarks/results/authoring-prototypes/2026-11-16/scale-pilot-01/samples.csv) ·
[process 중앙값 CSV](../../benchmarks/results/authoring-prototypes/2026-11-16/scale-pilot-01/process-medians.csv)

이번 범위에서는 AOT로 parser/AST 순회를 줄여도 큰 목록의 frame 산출 시간이 AST와 비슷했다.
코드에서 repeat와 component 진입마다 전체 collection을 포함한 environment를 복사하는 것을
확인했다. **이 복사가 원인 후보라는 해석은 추론**이다. 이번 실험은 복사/할당 수나 해당 함수만의
CPU 비용을 측정하지 않았으므로 원인의 비중을 확정하지 않는다. 별도 계수와 공유 environment 대안을
동일 출력·수명 조건으로 비교하는 것이 다음 작업이다.

## 근거와 한계

Windows/MSVC19.44, Release/parallel2다. 기존 build directory를 재빌드했으며 clean build 비용은
측정하지 않았다. 본 pilot은 size/mode 쌍을 회차마다 역순으로 바꾸며 **순차 실행**했다.
CTest의 별도 check9-process/54-frame은 정확성 검사이고 본 측정 통계에 섞지 않았다.
source manifest, 실제 command/size 인자, exe·프로필·원시 receipt hash와 재계산한 통계를 대조했다.
실행 중 source/exe 변경은 없었고 기존 사용자 로드맵 수정은 보존했다.
[구성](../../benchmarks/results/authoring-prototypes/2026-11-16/scale-configure-01.json) ·
[빌드](../../benchmarks/results/authoring-prototypes/2026-11-16/scale-build-01.json) ·
[전체 회귀](../../benchmarks/results/authoring-prototypes/2026-11-16/scale-contracts-01.json) ·
[pilot controller](../../benchmarks/results/authoring-prototypes/2026-11-16/scale-pilot-controller-01.json)

다른 PC 작업·OS/cache·CPU affinity를 통제하지 않았고 작은 구간은 clock/scheduler 영향을 받는다.
pure layout·allocator/메모리·대규모 가상화·일반 제약 layout·local component state·OS input/IME/접근성·
픽셀/GPU·통제 생산성은 미검증이다. scope 복사 개선 전후의 인과 비교와 G2·최종 Core/문법 선정도 후속이다.
