# P2-12 Hybrid 입력 형식 사전 검사 대안 규약

등록일: **2026-11-16 · Asia/Seoul**. [기계 규약](../../fixtures/hybrid-input-preflight.json).
[기존 staging 복사 계수](MODEL_TRANSACTION_COPY_PROTOCOL.md)의 Hybrid7단계와8/32/128 row를 재사용한다.
잘못된 외부 입력도 모델을 복사한 뒤 거부하던 경계를 명시적 입력 metadata 대안과 비교한다.
SDK/경쟁 framework·전경 창은 사용하지 않는다. timing/메모리와 최종 architecture 순위는 판정하지 않는다.

## 대안과 기본 경계

Widget에 선택적인 event Value의 variant type을 선언하는 `typed_input<T>(widget)`을 추가한다.
화면에 표시하는 node value나 button role로 입력 형식을 추측하지 않는다. Description 검증은
callback 없는 metadata와 Value 범위 밖 type index를 거부하며, prepare는 검증 후 handler와 metadata를
같은 snapshot에 설치한다. 선언과 callback 본문의 일치는 작성자 책임이며 범용 compile-time type system은 아니다.

두 정책 모두 같은 metadata-bearing 소스로 빌드한다.

| 정책 | 입력 형식 검사 시점 |
|---|---|
| callback-type | 기존 callback 내부 input_value에서 검사. 잘못된 입력도 staging copy1회 |
| preflight-type | 유효 owner/prepared/revision/style/handler/enabled 확인 후 metadata와 variant index를 비교. 틀리면 callback·staging 없이 같은 invalid_argument로 거부 |

사전 검사는 Value의 네 형식(monostate/bool/int64/string)만 다룬다. 형식은 맞지만 범위를 벗어난 값,
domain ID 오류, partial-write 오류 등은 기존 staging·검사·rollback을 유지한다.
metadata가 없는 callback도 기존 callback 시점 검사를 유지한다. 오래된/없는/disabled/종료된 event는
형식 검사보다 먼저 false가 된다. 실제 callback의 모델 복사와 revision 갱신은 변경하지 않는다.

GUI_HYBRID_PREFLIGHT_INPUT은 별도 연구 target의 PRIVATE 정의다. metadata 필드/저장/검증과 helper도
GUI_HYBRID_INPUT_STUDY에서만 컴파일한다. 일반 Hybrid target과 기존 계수는
callback-type을 유지하고 자동 승격하지 않는다. DynamicList의 명시 metadata 등록도
GUI_HYBRID_INPUT_STUDY 연구 target에서만 적용한다. metadata 저장/검증 코드의 메모리·시간 비용은 별도 미계측이다.

## 검증과 계수

같은7단계 initial/missing_handle/typed_rejected/missing_id_rejected/partial_write_rejected/incremented/idle에서
두 정책×counts/control의 전체 frame이 같아야 한다. actual registered_typed_inputs는 N이어야 한다.
기존 base protocol hash와 추가 input protocol hash, 실제 policy/실행·style 통계를 보존한다.

| 항목 | callback-type | preflight-type |
|---|---:|---:|
| typed_rejected의 완료 copy | 1 | 0 |
| missing ID / partial write / 정상 증가 각 copy | 1 | 1 |
| initial / missing handle / idle / teardown copy | 0 | 0 |
| counts3개 process의 합계 copy | 12 | 9 |
| counts3개 process의 논리 records/fields | 672/2,016 | 504/1,512 |

control은 counter null이며0으로 대체하지 않는다. 두 probe 모두 timings:null/allocation_bytes:null이다.
**새 process12개·84 frame·rollback36회**를 수집한다. 사전 검사로 절감한3 copy는 실패 입력만의
결과이며 정상 변경/성능/메모리 절감률로 환산하지 않는다. 과거 binary의 timing과 직접 합치지 않는다.

별도 native unit을 두 정책으로 빌드해 네 Value 형식의 valid4/cross-type12쌍, callback 실행 여부,
model/frame 보존, semantic 범위 오류, metadata 없는 fallback, failed prepare의 snapshot 보존,
unprepared/missing/disabled/stale revision/style/expired event 순서, owner move와 style 복구를 확인한다.

```powershell
cmake -S . -B out/authoring-contract -DGUI_BUILD_HYBRID_INPUT_STUDY=ON -DGUI_BUILD_MODEL_COPY_STUDY=ON -DGUI_BUILD_DYNAMIC_LIST=ON -DGUI_BUILD_HYBRID=ON
cmake --build out/authoring-contract --config Release --parallel 2
python tools/hybrid_input_preflight.py --build out/authoring-contract --output out/hybrid-input-run
```

이 실험은 일반 후보의 출력/수명 회귀와 기존 네 경로 copy suite도 다시 검증한다. 고정 소스 commit/
manifest·실제 명령/size·exe/recording/process receipt SHA-256과 generated Release 정의를 연결한다.
정상 변경의 전체 모델 복사 축소·메모리/순수 layout·일반 중첩 수명·통제 비교·G2/제품 Core는 후속이다.
