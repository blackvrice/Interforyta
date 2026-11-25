# P8-03 바인딩 인스펙터

Windows Settings에서 `F12`를 누르고 Name 또는 Save를 `Ctrl+클릭`한다. `username -> can_save [computed]`는 계산이 실제로 읽은 필드를, `can_save -> Save [10] active`는 해당 Save 세대에 알림을 전달할 수 있는 구독을 표시한다. Name을 지우면 현재 상태 개정에서 `Save eligibility false`로 전환된다.

## 콘솔 재현

`gui_core_inspector`에서 다음 명령을 입력한다.

```text
select 10
name ""
remove-save
name Guest
restore-save
select 11
binding-probe
quit
```

1. Settings가 Save `[10]`에 구독을 연결한다. `name ""`으로 기존 입력 게시 경로를 통해 이름을 지우면 구독은 활성 상태를 유지하면서 Save가 비활성화된다.
2. `remove-save`가 Save 세대를 제거한다. 아직 핸들이 보유된 구독은 `retired target`으로 표시된다. `restore-save`는 새 세대 `[11]`에 새 구독을 연결하고 이전 구독 핸들을 해제한다. 보고서에서 새 활성 구독과 만료된 약한 참조 1개를 함께 확인한다.
3. `binding-probe`의 독립 Core 재현은 계산의 분기를 바꿔 입력을 `username`에서 `alternate_name`으로 전환한다. 결과 값이 같아도 실제 의존 관계가 갱신되며 평가에 실패한 트랜잭션은 기존 관계를 보존한다.
4. 재현에서 Save를 같은 키로 다시 삽입하고 구독 등록을 생략하면 `Binding broken [missing active subscription for Save [3]]`이 표시된다. 이어 새 세대에 등록하고 실제 알림이 도착하는지 확인한다. 구독 핸들을 해제하면 약한 참조의 잔여 항목이 `Expired subscription entries 1`로 표시되고 기존 게시 경로에서 정리된다.

## Core 계약

`StateStore::inspectBindings()`는 현재 게시된 상태 개정, 정의 순서의 필드·타입·계산 여부, 계산에 사용된 직접 의존 관계, 등록 순서의 구독 대상 세대와 상태를 독립 사본으로 돌려준다. 구독 상태는 `active`, `target_unmounted`, `disconnected`로 구분한다. 만료된 약한 참조에는 대상이 남아 있지 않아 개수로 집계한다. 가시성이 바뀌어도 마운트가 유지되면 구독 수명은 유지된다.

UI 소유 스레드에서 호출하며 값 게시 준비 중에는 `busy`, 닫힌 뒤에는 `closed`를 돌려준다. 캡처는 읽기 전용이며 필드와 구독 메타데이터만 복사한다. 필드 이름과 기대하는 소비자는 호스트가 지정한다. Settings 보고서는 기대하는 Save 세대와 실제 활성 구독을 대조한다.

## 검증 명령

```powershell
cmake --build build --config Release --target gui_core_state_tests gui_core_inspector
ctest --test-dir build -C Release -R '^core_(state|binding_inspector)_contracts$' --no-tests=error --output-on-failure
```

SDK 어댑터를 켠 Windows 빌드에서는 `sdk_settings_inspector`가 격리된 Win32 패널을 열어 Name 변경과 Save의 제거·재삽입을 확인한다.

Windows Release 65개, 설치 소비자 1개와 설치 예제 18개, AddressSanitizer 10개, SDK·Settings 11개가 통과했다. [검증 원자료와 콘솔 재현](../benchmarks/results/phase8/2026-11-25/binding-inspector-01/summary.json)
