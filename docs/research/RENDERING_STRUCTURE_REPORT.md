# P2-09 렌더링 구조 대안 연구 결과

**2026-11-18 · Asia/Seoul**에 P2-09를 완료했다. 장면 트리를 직접 순회하는 즉시 방식,
프레임 분리형 display list, 유지형 장면 그래프, 유지형 그래프와 dirty tile을 결합한 네 경로를 구현했다.
네 경로는 정수 클리핑과 source-over 합성에 같은 CPU 픽셀 처리기를 사용한다.
그리기 순서와 부분 복구 규칙은 등록 규약에 기록했다. [등록 규약](RENDERING_STRUCTURE_PROTOCOL.md)

## 정확성과 실패 복구

- 16개 상태로 구성된 작은 장면을 네 방식과 계수 유무로 실행해 **128개 framebuffer의 모든 픽셀**을
  독립 Python 기준과 대조했다. 원본 장면과 각 편집도 독립 기준으로 검증했다.
- 32·128·512개 카드에서 네 방식의 전체 출력 지문이 초기 배치, 화면 유지, 색상·이동·숨김·clip·텍스처 변경,
  선언 순서 변경, 삭제·재삽입, resize, 오류 거부와 재시도에서 일치했다.
- 같은 텍스처·clip의 70개 명령이 최대 64개 한도에 따라 두 배치가 됐다. 중간 텍스처와 clip을 각각 바꾸자
  다섯 배치가 됐다. 여러 반투명 사각형이 겹친 장면에서 선언 순서 변경 결과도 확인했다.
- 유효하지 않은 텍스처 ID는 픽셀 처리 전에 거부했다. 첫 명령이 픽셀을 바꾼 뒤 실패를 주입했을 때
  전체 경로는 미게시 프레임을 버렸고, 512개 카드의 dirty 경로는 백업한 **384픽셀**을 복원했다.
  이전 framebuffer 보존과 같은 편집의 재시도를 모두 검증했다.
- 유지형 해석 결과가 원본 트리를 소유하지 않는다는 것을 약한 참조로 확인했다.

## CPU 비교

등록한 36개 비계측 process를 순차 실행했다. 각 process에서 warmup 2회를 제외하고 6회씩 집계했다.
오류 주입 시도는 정확성에 포함했고 성공한 event만 비용 통계에 넣어 **3,024개** 표본을 보존했다.
아래는 512개 카드의 세 process 중앙값에 대한 중앙값이다. 시간은 µs이고 괄호는 세 중앙값의 범위다.
타일·명령·배치 수는 별도 계수 실행의 관찰값이다.

| 동작 | 방식 | 타일 / 명령 / 배치 | 편집·검증 | 준비 | 실행 | 게시 |
|---|---|---:|---:|---:|---:|---:|
| initial | immediate | 960 / 1024 / 683 | 234.6 | 0.2 | 1375.8 (1373.0~1386.0) | 0.1 |
| initial | display | 960 / 1024 / 683 | 233.0 | 64.0 | 1321.8 (1317.5~1358.7) | 0.1 |
| initial | retained | 960 / 1024 / 683 | 239.5 | 352.4 | 1359.8 (1315.8~1381.2) | 16.6 |
| initial | dirty | 960 / 1024 / 683 | 239.8 | 363.3 | 1364.5 (1308.3~1364.8) | 14.8 |
| idle | immediate | 960 / 1024 / 683 | 222.6 | 0.2 | 1380.1 (1370.7~1395.2) | 0.6 |
| idle | display | 960 / 1024 / 683 | 227.2 | 67.5 | 1323.5 (1318.5~1356.4) | 0.6 |
| idle | retained | 960 / 1024 / 683 | 220.9 | 0.3 | 1356.1 (1307.5~1360.0) | 27.9 |
| idle | dirty | 0 / 0 / 0 | 218.1 | 0.3 | 0.2 (0.2~0.4) | 12.7 |
| color | immediate | 960 / 1024 / 683 | 239.8 | 0.2 | 1380.1 (1375.5~1385.9) | 1.4 |
| color | display | 960 / 1024 / 683 | 241.6 | 70.3 | 1332.1 (1317.2~1363.7) | 1.3 |
| color | retained | 960 / 1024 / 683 | 224.6 | 74.9 | 1347.0 (1304.3~1350.2) | 50.7 |
| color | dirty | 6 / 13 / 10 | 205.6 | 249.6 | 18.3 (18.0~18.3) | 22.4 |
| reorder | immediate | 960 / 1024 / 683 | 233.4 | 0.2 | 1369.9 (1363.4~1416.5) | 0.7 |
| reorder | display | 960 / 1024 / 683 | 235.2 | 65.3 | 1328.8 (1324.9~1371.7) | 0.9 |
| reorder | retained | 960 / 1024 / 683 | 220.5 | 59.0 | 1357.4 (1307.2~1394.6) | 52.0 |
| reorder | dirty | 12 / 21 / 15 | 225.7 | 233.2 | 29.1 (28.5~29.3) | 22.9 |
| resize | immediate | 532 / 665 / 446 | 233.9 | 0.2 | 836.7 (834.1~850.5) | 17.1 |
| resize | display | 532 / 665 / 446 | 225.8 | 43.9 | 801.7 (797.6~824.1) | 10.7 |
| resize | retained | 532 / 665 / 446 | 216.7 | 146.6 | 813.2 (792.0~818.5) | 74.0 |
| resize | dirty | 532 / 665 / 446 | 223.2 | 147.9 | 829.5 (800.9~830.5) | 77.6 |

512개 카드에서 색 하나를 수정할 때 유지형 전체 재생은 **960타일·1,024명령**,
dirty 방식은 **6타일·13명령**으로 같은 출력을 만들었다. idle의 dirty 실행은
그리기 명령을 제출하지 않았다. resize에서 네 방식이 새 화면 전체를 그렸다. 부분 갱신에는
명령 차이 계산, 영향 영역 백업, 배경 복원, 겹친 명령 재생 비용이 들어간다.

즉시 방식은 장면 순회를 실행 구간에 포함한다. 나머지 방식은 평탄화 또는 유지형 노드 해석을
준비 구간에 포함한다. 이 구간 정의를 적용해 원시 기록을 해석한다. 표는 동일 장면의 Windows
x64 Release 로컬 측정이다. 실제 GPU 제출·래스터화 비용과 OS 화면 표시 검증은 P2-11 및 제품 단계에 있다.

측정 소스는 `d04326c`이며 MSVC 19.44.35228.0로 빌드했다.
전체 CTest **126개**와 Python 테스트 **430개**가 통과했다.
[전체 회귀](../../benchmarks/results/authoring-prototypes/2026-11-18/render-structure-contracts-01.json) · [원시 실행·계수·통계](../../benchmarks/results/authoring-prototypes/2026-11-18/render-structure-01/summary.json) · [감사](../../benchmarks/results/authoring-prototypes/2026-11-18/render-structure-audit-01.json)

같은 구성은 Visual Studio x64와 Python이 있는 환경에서 재현할 수 있다.

```powershell
cmake -S . -B out/render-review -G "Visual Studio 17 2022" -A x64 -DGUI_BUILD_RENDERING_STUDY=ON
cmake --build out/render-review --config Release --target gui_rendering_study_counts gui_rendering_study_timing
ctest --test-dir out/render-review -C Release -R rendering_structure_native_contracts --output-on-failure
python tools/verify_rendering_study.py --counts out/render-review/Release/gui_rendering_study_counts.exe --timing out/render-review/Release/gui_rendering_study_timing.exe --output out/new-rendering-evidence
```
