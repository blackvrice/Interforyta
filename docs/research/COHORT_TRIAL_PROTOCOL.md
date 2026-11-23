# P1-10 독립 참여군 실험 규약

P1-08의 R4 네이티브 확인을 재사용해 Qt Quick, Slint, Dear ImGui, RmlUi에서 같은 변경과 원인을 가린 진단을 실행한다. 기준선은 P1-08 완료 커밋 `a2803245bc4534dc5c2120ff1ee8ebfc3ed8c436`이다. [배정과 과제 고정 입력](../../fixtures/cohort-trial.json) · [R4 반복 변경 결과](REPEATED_CHANGE_REPORT.md)

## 참여군과 실행 조건

| 그룹 | 등록 수 | 배정 기준 |
|---|---:|---|
| `ai` | 4 | 동일 모델·도구 버전·설정·프롬프트 조건. 참가자마다 이전 내용이 없는 독립 세션 |
| `human-under-two` | 4 | 직업 UI 개발 경력 2년 미만 |
| `human-two-plus` | 4 | 직업 UI 개발 경력 2년 이상 |

각 그룹에는 서로 다른 실행자 네 명 또는 세션 네 개를 등록한다. 참여자는 자기 작업 코드와 실험 기록의 수집 범위를 확인하고 동의한 뒤 등록한다. 연구 규약이나 이전 해답을 접한 사람은 운영 파일럿에 배정한다. 본 실험 데이터에는 배정 ID, 경력, 프레임워크별 친숙도와 도구 조건만 남긴다. 경험 수준은 프레임워크별로 미사용(`none`), 가끔 사용(`occasional`), 정기 사용(`regular`) 중 하나다. 현장 환경에서 공개 모델 이름 외 배포 정보를 볼 수 없는 경우 제공 범위를 운영 기록에 적는다.

공통으로 편집기, 셸, 해당 슬롯 과제 파일과 프레임워크의 공식 문서를 사용한다. 사람군은 AI 보조 없이 작업한다. AI군은 `p110-packet-v1` 과제 문구 및 보조 설명을 공유하고 다른 참가자의 세션과 수정 결과를 열람하지 않는다. 한 참가자의 여덟 슬롯에서는 동일 편집 환경과 도구 조건을 유지한다. 초기 설치와 기준선 빌드는 운영자가 미리 준비한다.

## 배정과 검증

- 그룹마다 P1-08의 균형 순서 네 줄을 한 번씩 배정한다. 대상이 각 위치에 한 번 등장하고 방향을 구분한 12가지 인접 조합이 한 번씩 나온다. 위치별·대상별로 변경 선행과 진단 선행을 2:2로 배정한다. 대상마다 변경과 진단을 한 번씩 수행해 1인 8슬롯, 그룹 32슬롯, 전체 96슬롯을 계획했다.
- 변경 슬롯은 독립 기준선에서 시작한다. 100개 카드의 표시 라벨에 `Stack: ` 접두사를 붙이고 배치·상태 갱신·해제를 유지한다. 진단 슬롯은 `Panel: ` 접두사가 기대값인 상태에서 첫 카드의 실제 표시가 다른 소스와 증상을 제공한다. 운영자 기록에는 주입 위치와 정상 프레임 지문이 있다.
- 한 슬롯의 `packets/<참여자>/<슬롯>/`만 전달한다. `task.json`에는 요구사항과 실패 증상이, `source/`에는 해당 대상의 수동 소스가 있다. 운영 폴더 `private/`, Git 저장소, 다른 참가자의 작업은 운영자가 보유한다. 전달 환경의 별도 접근 제어는 운영자가 설정한다. 묶음 생성 도구는 운영자와 참가자의 OS 권한을 설정하지 않는다.
- 참여자는 발급받은 기존 파일을 수정하고 운영자에게 검사본을 돌려준다. 운영자는 코드를 검토하고 격리된 실험 환경에서 빌드한다. 준비된 기준선의 빌드에 제출본을 적용하고 네이티브 관찰 12개와 생성·좁은 배치·갱신·해제 RGB 프레임을 검증한다. 프레임 SHA-256이 같은 호스트의 기준 결과와 일치해야 한다. 빌드 및 미리보기 실패를 보존하고 같은 슬롯에서 다시 제출할 수 있다.

## 시간과 판정

운영자는 준비 빌드를 마친 뒤 과제를 발급하고 바로 전달한다. 발급 시각부터 첫 검증 통과까지가 변경 TTM 또는 진단의 복구 경과다. 원인 발견 TTD는 진단 슬롯 발급부터 최초로 확인된 원인 보고까지다. 보고에는 `source/` 기준 파일명, 1부터 세는 줄 번호, 실제·기대 문자열 조각을 담는다. 두 문자열 조각은 끝 공백을 제외한다. 원인 보고 접수 시 정오답을 알려주지 않는다. 첫 통과 전 정확한 보고가 없으면 TTD는 `null`이다. TTM과 복구 경과에는 전달·검토·빌드 대기 시간이 포함된다.

운영자는 한 번에 한 슬롯을 발급하고 종료해 참가자 간 빌드 대기가 겹치지 않게 한다. 각 슬롯의 발급 후 30분을 공통 운영 상한으로 삼는다. 운영자가 초과 슬롯을 `time-limit`으로 종료하고, 참여 중단과 환경 실패도 각각 표시한다. 시간 상한과 발급 직후 전달 여부는 운영자가 적용 상황을 기록한다. 시간 통계에는 통과한 슬롯만 사용하고 미배정·착수 전·중단·실패 횟수를 함께 확인한다. `summary`는 그룹·대상·과제별 시간 표본 수와 중앙값·범위, 실행 위치별 상태와 친숙도를 제공한다. 같은 요구를 반복하면서 얻은 학습은 이후 슬롯에 영향을 줄 수 있다. 순서별 표본을 함께 보고 작은 그룹의 탐색 결과를 프레임워크 순위로 사용하지 않는다.

P1-10 완료에는 실제로 등록한 그룹의 반복 실행 기록, 누락·실패·경험 차이와 순서를 함께 분석한 결과가 필요하다. 운영자가 정답을 알고 수행하는 파일럿은 검증 도구의 증거로 보존하며 본 실험에는 집계하지 않는다.

## 운영 명령

Windows에서 잠금된 Qt·Slint·Dear ImGui·RmlUi와 기존 CMake/MSVC 환경을 사용한다. 아래 명령은 운영자만 실행한다. 새 실험마다 새 `--study` 경로를 사용한다. [실험 실행기](../../tools/cohort_trial.py)

```powershell
python tools/cohort_trial.py --study out/p110-study prepare --deps .deps
python tools/cohort_trial.py --study out/p110-study enroll human-under-two-01 out/participant.json
python tools/cohort_trial.py --study out/p110-study begin human-under-two-01 1
python tools/cohort_trial.py --study out/p110-study attempt human-under-two-01 1
python tools/cohort_trial.py --study out/p110-study begin human-under-two-01 2
python tools/cohort_trial.py --study out/p110-study finding human-under-two-01 2 out/finding.json
python tools/cohort_trial.py --study out/p110-study attempt human-under-two-01 2
python tools/cohort_trial.py --study out/p110-study summary
```

`enroll`은 아래 형식의 JSON을 받는다. AI의 `professional_ui_years`는 `null`이고 `ai_config`는 `model`, `tool_version`, `prompt_revision`, `settings` 문자열을 가진 객체다. 네 AI 세션의 설정이 같아야 한다.

```json
{
  "confirmed_independent": true,
  "prior_packet_access": false,
  "framework_experience": {"qt-quick": "occasional", "slint": "none", "dear-imgui": "none", "rmlui": "none"},
  "professional_ui_years": 1,
  "environment": "record the actual editor, shell and documentation tools",
  "ai_config": null
}
```

`finding`의 입력 키는 `file`, `line`, `actual_fragment`, `expected_fragment`다. 종료할 때는 `abandon ID 슬롯 사유`를 실행한다. 사유는 `time-limit`, `participant-stopped`, `environment-failure`, `interrupted-attempt`에서 선택한다. 이전 슬롯이 통과 또는 중단 상태여야 다음 슬롯을 발급한다.
