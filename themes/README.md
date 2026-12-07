# GraphicsUI 공식 테마 리소스 트리 (`themes/`)

`GraphicsUI`의 모든 공식 테마는 GCSS/GXML 단일 원본(Source of Truth) 리소스 트리로 구성됩니다.

## 디렉터리 구조

```text
themes/
├── common/                     # 모든 공식 테마가 상속하는 공통 기반
│   ├── manifest.json           # 공통 베이스 메타데이터
│   ├── tokens.gcss             # 46개 기본 Design Token
│   ├── controls.gcss           # 컨트롤별·상태별 기본 GCSS 규칙
│   ├── templates.gxml          # 표준 GXML ControlTemplate (PART_*, Presenter)
│   ├── materials/defaults.gcss # GPU 소재 프리셋
│   ├── animations/defaults.gcss# 공통 @keyframes 프리셋
│   └── LICENSE                 # MIT
└── official/                   # P29-06 ~ P29-12 그룹 A~G 공식 테마 패키지
    └── <theme_id>/
        ├── manifest.json
        ├── tokens.gcss
        ├── controls.gcss       # (선택, 미지정 시 themes/common/controls.gcss 상속)
        ├── templates.gxml      # (선택, 미지정 시 themes/common/templates.gxml 상속)
        └── LICENSE
```

## 검증 명령

```sh
python tools/validate_themes_tree.py --check
python tests/test_p29_themes_tree.py
```
