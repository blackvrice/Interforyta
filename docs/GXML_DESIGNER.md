# P8-08 GraphicsUI Designer

VS Code의 **GraphicsUI: Open Designer** 명령은 열린 GXML 문서 옆에 Hierarchy, Canvas, GXML·GCSS Inspector를 연다. Canvas는 C++ Core가 계산한 배치와 그리기 기록을 표시한다. Hierarchy·Canvas에서 컴포넌트를 선택할 수 있고 GXML 편집기의 커서 위치도 선택에 연결된다. 소스 열기 버튼은 선택한 요소 정의나 GCSS 규칙을 찾아간다. [VS Code Webview API](https://code.visualstudio.com/api/extension-guides/webview)

## 실행

```powershell
cmake -S . -B out/gxml-design -DGUI_BUILD_GXML_STUDY=ON -DBUILD_TESTING=ON
cmake --build out/gxml-design --config Release --target gui_gxml_designer_preview
code --new-window "--extensionDevelopmentPath=$PWD/editors/vscode" "$PWD/prototypes/gxml"
```

새 창에서 `core-settings.gxml`을 열고 명령 팔레트에서 **GraphicsUI: Open Designer**를 선택한다. 다른 빌드 폴더는 VS Code 사용자 설정 `graphicsUI.previewExecutable` 또는 환경 변수 `GRAPHICS_UI_PREVIEW`로 지정한다. Python과 GXML·GCSS·모델 연결은 기존 언어 서비스 설정을 따른다. [언어 서비스](GXML_LANGUAGE_SERVICE.md)

## 편집과 Preview 동작

1. Hierarchy나 Canvas에서 요소를 선택한다. GXML Inspector에서 해당 요소에 등록된 텍스트, 크기, 색과 글꼴, 배치 방향, 열 수, 활성 값 또는 클래스를 바꿀 수 있다. 펼쳐진 템플릿 노드는 원본 정의를 편집하므로 다른 인스턴스에도 반영된다.
2. GCSS Inspector에서 규칙과 기존 선언을 선택해 값을 바꾼다. Inspector에 보이지 않는 선언을 추가하려면 **Open GCSS source**로 원본을 연다.
3. Apply는 편집기 버퍼의 한 범위를 수정한다. 기존 값만 교체하거나 시작 태그에 속성 하나를 삽입하며, 주변 주석·인용부호·공백은 보존한다. 원본 편집기에서 Save, Undo, Redo를 사용할 수 있다.

언어 서버는 GXML·GCSS·모델의 지문과 열린 문서의 개정을 모두 확인한다. 후보 소스가 공유 컴파일러를 통과하면 범위 패치를 반환하고, 확장은 적용 전 실제 버퍼를 다시 대조한다. 이전 개정에서 보낸 편집이나 잘못된 속성 값은 거부한다.

Preview는 별도 프로세스에서 검증된 `.guir`를 `DocumentSession`에 마운트한다. 같은 IR에서는 기존 프레임을 재사용한다. 저장 전 소스 편집과 파일 감시를 반영하며, 새 소스나 렌더러 실행에 실패하면 마지막 정상 Canvas를 유지하고 진단을 표시한다. 수정한 소스가 다시 유효해지면 Canvas를 갱신한다.

현재 Preview의 단일 화면은 최대 1024×768 논리 픽셀이다. Core의 사각형·텍스트·클립 기록을 브라우저 Canvas에 그리고 텍스트는 편집기 환경의 글꼴로 표시한다. 등록 모델에는 타입별 샘플 값이 제공된다. 실제 앱 상태·GPU 픽셀·드래그 배치와 창 도킹은 후속 범위다.

## 검증

```powershell
ctest --test-dir out/gxml-design -C Release -R '^gxml_designer_contracts$' --no-tests=error --output-on-failure
```

실제 편집기 검증은 네 예제 파일을 격리 작업 폴더에 복사한 뒤 VS Code에 `--extensionDevelopmentPath`와 `--extensionTestsPath`를 전달한다. 경로는 각각 `editors/vscode`와 `tests/vscode_designer_smoke.js`를 사용한다. 테스트 환경에서 `GRAPHICS_UI_PREVIEW`는 빌드한 실행 파일을 가리킨다. [확장 테스트 실행](https://code.visualstudio.com/api/working-with-extensions/testing-extension)

2026-11-26 Windows x64 Release 81/81, AddressSanitizer 4/4, Designer 계약 6개가 통과했다. VS Code 1.147.0의 280×128 Canvas와 10개 노드에서 소스 커서로 Save를 선택하고, 한글 Label과 GCSS 배경을 바꾸고, 원본과 Canvas의 Undo·Redo를 확인했다. 잘못된 소스나 네이티브 Preview 실행 실패가 발생했을 때 이전 픽셀을 유지했고 복구 후 새 색을 확인했다. VS Code 언어 서비스 회귀도 통과했다. [검증 기록](../benchmarks/results/phase8/2026-11-26/gxml-designer-01/manifest.json)
