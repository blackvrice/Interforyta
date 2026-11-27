# P11-01 외부 GraphicsSDK target 통합

2026-11-27 · GraphicsUI `ff105a2defecca9f2a2542af0213edf0a2fa240f`에서 시작.
기존 [스냅샷 보호 및 ABI 정책](GRAPHICSSDK_COMPATIBILITY.md)을 유지한다. P11-01은 **build/link provider 계약**이며 외부 Device/queue/fence/texture 공유 구현은 아니다.

## 구현

- 기본 `GUI_SDK_MODE=SNAPSHOT`: 기존 `GUI_SDK_SOURCE` verified stable snapshot, 30개 파일 hash, 원래 연구/compatibility 구분 및 수정 거부 그대로.
- 선택 `GUI_SDK_MODE=EXTERNAL`: `GUI_BUILD_SDK_ADAPTER=ON`일 때만 소비자가 먼저 제공한 `GraphicsSDK::Core` 정적 target를 사용한다. SDK snapshot 검증·경로 설정·SDK option 강제·별도 SDK `add_subdirectory`를 하지 않는다. 연구 target 조합 금지.
- 소비자 source target는 SDK project의 `GraphicsSDK_VERSION`, 설치 package는 소비자의 `find_package` version을 확인한다. 정확히 0.0.1 외에는 거부; 실제 adapter 컴파일은 `gfx::version` static assertion 및 public API를 확인한다. 동일 version 문자열만으로 다른 SDK revision의 binary ABI가 보장되지는 않는다.
- 기존 target와 snapshot 중복, 외부 target 부재/잘못된 type/두 번째 SDK target, version 부재/불일치, 두 provider 설정 동시 선언을 명시적으로 거부한다.
- `GraphicsUI::SdkRenderer`의 SDK dependency는 기존과 같은 private link. Core는 SDK 없이 별도 build/install/export 유지. 제품 adapter 자체의 install/export는 P19-02.
- 외부 소비자는 source 및 installed package를 각각 동일 process 내 UI와 직접 SDK 호출에 연결한다. CMake File API와 `gfx::buildFingerprint()` / renderer `Selection::sdk_fingerprint`를 대조한다. 생성 link plan에 같은 archive가 direct+transitive로 두 번 나타날 수 있지만 서로 다른 SDK archive나 두 번째 SDK target을 생성하지 않았다. 임의로 다른 이름의 SDK binary까지 전역 탐지하는 계약은 아니다.

## 실제 검증 (Windows)

MSVC 19.44.35228, CMake 4.3.1, Ninja Multi-Config Release/x64. Python 3.14.5.
SDK 최신 checkout HEAD는 `95967d2ea3c2412fa1b51ee21a2e8fcee0759a59`이고, 원래 존재한 테스트 파일 사용자 변경은 건드리지 않았다. 제품 pin은 `9ae01bb7cd7d5dae23f1064b20ee6641e0117848`이다.

| 검증 | 결과 |
|---|---|
| 현재 SDK source consumer | configure/build/link, explicit Mock, WARP 4×4 RGBA 전부 일치 |
| 현재 SDK installed target consumer | 같은 SDK source에서 별도 prefix로 install, configure/build/link, explicit Mock 및 WARP 4×4 RGBA 전부 일치 |
| 현재 SDK 선택·거부 | 11/11 negative configure, Core-only configure 1/1 |
| 고정 snapshot 기본 adapter | manifest 30개 검증 성공, 기존 pin rejection, Mock, WARP, Core/layout/registry test 및 nested external target 검사 포함 CTest 8/8 |
| 고정 snapshot external consumer | source 및 installed 각 1/1 Mock, 동일 fingerprint, 11/11 negative configure, Core-only configure 1/1 |
| SDK 없는 standalone Core | adapter OFF 새 Release 빌드, SDK cache 없음, Core component install, clean 외부 `find_package(GraphicsUI 0.0.1 EXACT)` 소비자 1/1 |
| workflow | SDK adapter CI에 외부 target 테스트와 path trigger 추가; 원격 runner 수용은 P19-04 결제/지출 한도 차단과 별개 |

최신 consumer source와 installed 모두 fingerprint
`8c31153515136da38fc23ea9335fd49d20b3d9bb642c0863be74961e4df292f3`.
고정 snapshot source·installed 및 기존 adapter 모두
`f087dfc25690055367ae4df0fbb8d3b9533b348522ce3450e5d20997d0416f5d`.
두 fingerprint가 다르며 기존 고정 pin을 변경하지 않았다.

고정 adapter WARP 회귀는 rect 652, geometry 712, composition 1,004, visual 2,420, glyph 2,688픽셀 검사, invalid geometry 18 및 DPI 4개를 확인했다. 기존 composition/visual tolerance 최대 채널 차 1 기준 유지. 현재 SDK 두 외부 경로는 총 32픽셀 exact RGBA. WARP는 소프트웨어 D3D12이며 실제 물리 GPU/창/다중 플랫폼 GPU 수용을 대체하지 않는다. Linux/macOS 실행과 외부 Device/queue 연동은 이후 ID에서 진행한다.

## 실패·복구 이력

1. 제한 개발 환경의 Visual Studio nested build가 300초 timeout으로 종료되어 유효한 runtime 결과 없음. 별도 Ninja 재시도는 compiler ABI probe에서 MSVC C1902(PDB manager)로 실패했다. 후속 정상 개발 도구 환경에서 성공. 실패 log 별도 보존.
2. 최초 고정 pin CTest 7/8: nested fixture가 SDK 전체 checkout의 예제 소스를 활성화했지만 verified minimal snapshot에는 예제 소스가 없다. 소비자 fixture가 실제 제공 입력에 맞게 예제 옵션을 결정하고, Mock-only Windows에서는 D3D12를 명시적으로 끄도록 보강했다. 제품 구현/SDK pin/검사 기준은 변경하지 않았다. 최종 고정 경로 8/8.
3. 기존 renderer `shadowRamp` MSVC C4244 수치 변환 경고가 관측됐다. 해당 함수 및 기존 동작은 이 공급 계약 작업의 변경 범위 밖이다. 신규 renderer 기능의 성능·ABI 안정화 주장 없음.

## 재현

Visual Studio x64 Developer PowerShell에서 (기존 출력과 구분된 새 경로 선택):

```powershell
python tests/test_external_sdk_target.py --source . --sdk-source D:/source/GraphicsSDK `
  --scratch out/p11-external-replay --cmake (Get-Command cmake).Source `
  --generator "Ninja Multi-Config" --configuration Release --parallel 6 --warp

cmake -S . -B out/p11-pin-replay -G "Ninja Multi-Config" `
  -DGUI_BUILD_SDK_ADAPTER=ON -DBUILD_TESTING=ON
cmake --build out/p11-pin-replay --config Release --target gui_sdk_adapter_tests gui_core_contract_tests gui_core_layout_tests
ctest --test-dir out/p11-pin-replay -C Release -R "^(sdk_adapter_(mock_contracts|warp_contracts|pin_rejection|external_target_contracts)|core_(contracts|layout_contracts)|development_roadmap_(contracts|sync))$" --output-on-failure
```

`--make-program`은 PATH에 Ninja가 없을 때 명시한다. SDK adapter CTest는 검증된 stable snapshot으로 두 외부 consumer를 실제 build/run한다. 최신 SDK 소비자 검사는 별도로 독립 실행한다. [원자료·검증 manifest](../benchmarks/results/phase11/2026-11-27/external-sdk-target-01/manifest.json).

**P11-01 완료 기준:** 두 provider 및 Core-only, 정상/오류 구성, 링크 graph와 runtime fingerprint 확인. GUI-UP-01의 Device/queue/texture 및 세 GPU backend 범위는 P11-02~10에 남는다.
