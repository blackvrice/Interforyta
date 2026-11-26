# P8-07 GXML·GCSS 언어 서비스

VS Code 개발 확장이 `.gxml`과 `.gcss`를 인식하고 Python 3.11 이상의 언어 서버를 실행한다. 확장은 VS Code의 XML·CSS 문법 색상과 GraphicsUI의 타입 검사, 자동완성, hover, 정의 이동을 연결한다. Windows x64 VS Code 1.147.0의 Extension Development Host에서 검증했다. [VS Code 확장 테스트](https://code.visualstudio.com/api/working-with-extensions/testing-extension)

저장소 루트에서 아래 명령을 실행한 뒤 새 창에서 `core-settings.gxml` 또는 `core-settings.gcss`를 연다. 기본 실행기는 PATH의 `python`이다. 설치 위치를 지정하려면 VS Code 사용자 설정의 `graphicsUI.pythonPath` 또는 프로세스의 `GRAPHICS_UI_PYTHON`에 실행 파일을 지정한다.

```powershell
code --new-window "--extensionDevelopmentPath=$PWD/editors/vscode" "$PWD/prototypes/gxml"
```

## 문서와 관련 파일

같은 디렉터리의 `screen.gxml`, `screen.gcss`, `screen.model.json`이 기본 조합이다. 이름이 다른 파일은 같은 디렉터리의 `.graphicsui.json`에 연결을 지정한다. 예제의 등록 모델과 스타일은 다음 설정을 사용한다.

```json
{
  "documents": {
    "core-settings.gxml": {
      "style": "core-settings.gcss",
      "model": "registered.model.json"
    }
  }
}
```

- GXML 자동완성은 부모 슬롯과 등록 타입을 기준으로 요소와 속성을 제안한다. 바인딩은 호스트 필드 타입과 쓰기 가능 여부를, 이벤트는 명령 시그니처와 TwoWay 쓰기 대상을 확인한다.
- GCSS는 Core 타입·클래스·ID·상태 선택자, 등록 속성, 테마 토큰과 타입이 맞는 리소스를 제안한다. 속성과 바인딩의 타입을 hover에 표시하며, 로컬 템플릿·리소스, 모델 필드·명령, GCSS ID·토큰의 정의로 이동할 수 있다.
- 열린 문서는 편집기의 저장 전 내용으로 검사한다. 닫힌 관련 파일은 디스크에서 읽는다. 확장의 파일 감시가 생성·수정·삭제를 알리면 관련 문서를 재검사한다. 오류를 해결하면 이전 진단을 지우고, 이미 처리한 편집 개정보다 오래된 변경은 건너뛴다.

## LSP와 IR

일반 LSP 클라이언트는 `python tools/gxml_lsp.py`를 stdio 서버로 실행할 수 있다. 서버는 전체 문서 동기화, UTF-16 위치, `publishDiagnostics`, completion·hover·definition을 제공한다. 외부 파일 재검사는 클라이언트의 `workspace/didChangeWatchedFiles`에 연결한다. 진단은 CLI와 같은 컴파일러의 오류 코드를 전달한다. [Language Server Protocol 3.17](https://microsoft.github.io/language-server-protocol/specifications/lsp/3.17/specification/)

`graphicsUI/documentIr` 요청에 열린 문서의 `textDocument.uri`를 전달하면 현재 0.3 IR의 SHA-256, 원본 개정·지문과 확장한 노드·규칙의 위치를 반환한다. 정의와 각 `Use` 위치는 별도로 제공한다. 해시는 디스크 파일이나 편집기 버퍼로 실제 컴파일한 바이트에 대응한다. 컴파일 오류가 있는 개정에는 `null`을 반환한다. VS Code 확장은 `documentIr(uri)`로 같은 응답을 제공한다. [제품 IR 계약](GXML_DOCUMENT_IR.md)

Designer는 `graphicsUI/designSnapshot`과 `graphicsUI/designPatch`로 같은 편집기 버퍼와 컴파일러를 사용한다. [시각 편집과 Core Preview](GXML_DESIGNER.md)

## 재현과 검증

```powershell
python tests/test_gxml_lsp.py -v
ctest --test-dir out/gxml-build -C Release -R '^gxml_(compiler|core_document|ir|aot|lsp)_contracts$' --no-tests=error --output-on-failure
```

두 번째 명령은 `GUI_BUILD_GXML_STUDY=ON`과 `BUILD_TESTING=ON`으로 구성하고 빌드한 디렉터리를 사용한다. 실제 편집기 검증은 `prototypes/gxml`의 네 예제 파일을 격리 작업 폴더에 복사한 뒤 그 폴더를 VS Code Extension Development Host로 연다. `--extensionDevelopmentPath`에 `editors/vscode`, `--extensionTestsPath`에 `tests/vscode_gxml_smoke.js`를 지정한다. 스모크 테스트는 복사한 모델 파일을 외부에서 수정하고 복원한다.

2026-11-26 Windows Release 직렬 CTest 80/80 및 LSP 프로세스 계약 9개가 통과했다. 앞선 병렬 실행에서는 기존 `runtime_components_tool_contracts` 하나가 30초 제한에 걸렸다. 직렬 재실행에서도 같은 제한을 적용했다. VS Code에서 GXML 명령 및 GCSS 속성 자동완성, hover, 모델 필드·GXML ID 정의 이동, 한글·이모지 뒤의 진단 열, 외부 모델 파일 변경·복원, IR 지문의 원상 복구를 확인했다. [검증 기록](../benchmarks/results/phase8/2026-11-26/gxml-language-service-01/manifest.json)
