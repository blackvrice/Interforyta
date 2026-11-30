# External dependencies

GraphicsUI's own source is MIT. This does not relicense external code, tools, fonts or binaries.
Competitor source and binaries are stored under ignored `.deps/`. Core includes generated Unicode data, and the Unicode license is installed with Core. An application distributor must retain the relevant upstream notices.

| Dependency | Research use | Upstream terms / notice |
|---|---|---|
| GraphicsSDK 0.0.1 | isolated public-API probe | [MIT at pinned source](https://github.com/blackvrice/GraphicsSDK/blob/9ae01bb7cd7d5dae23f1064b20ee6641e0117848/LICENSE) |
| Dear ImGui 1.92.1 | competitor + official Win32/OpenGL2 backends | [MIT](https://github.com/ocornut/imgui/blob/v1.92.1/LICENSE.txt); upstream embedded stb notices apply |
| RmlUi 6.1 | competitor + official backend | [license files](https://github.com/mikke89/RmlUi/tree/6.1); third-party container notices remain upstream |
| FreeType 2.13.3 | RmlUi font engine and isolated P7-01 raster probe | [FTL/GPL terms](https://github.com/freetype/freetype/blob/VER-2-13-3/docs/LICENSE.TXT) |
| HarfBuzz 12.3.2 | Isolated Windows OpenType shaping probe | [official release and upstream notices](https://github.com/harfbuzz/harfbuzz/releases/tag/12.3.2) · [COPYING](https://raw.githubusercontent.com/harfbuzz/harfbuzz/12.3.2/COPYING) |
| xcb-imdkit 1.0.6 (Ubuntu 1.0.6-1) | optional Linux external XIM protocol fixture only; not a product dependency | [upstream](https://github.com/fcitx/xcb-imdkit); LGPL-2.1 / LGPL-2.1+, ISC and BSD-1-Clause component notices in [verification package archive](benchmarks/results/phase11/2026-11-29/linux-x11-inline-xim-01/package-notices.zip) |
| Tree-sitter 0.25.9 + cpp 0.23.4 / css 0.23.2 / xml 0.7.0 | optional P13-05 syntax benchmark comparison only (`GUI_BUILD_SYNTAX_STUDY`); stored under ignored `.deps/tree-sitter/` | [MIT](https://github.com/tree-sitter/tree-sitter/blob/v0.25.9/LICENSE); grammar repositories are also MIT |
| Unicode 17.0.0 UCD | Generated extended grapheme properties in Core and an upstream conformance fixture | [Unicode License v3](third_party/unicode/17.0.0/license.txt) · [Pinned sources](third_party/unicode/17.0.0/SOURCES.json) |
| Qt 6.8.3 | competitor executable only | [Qt licensing](https://doc.qt.io/qt-6.8/licensing.html); check each distributed module's LGPL/GPL/commercial terms |
| Slint 1.13.1 | competitor generated C++ and runtime | [upstream license options](https://github.com/slint-ui/slint/tree/v1.13.1): GPL-3.0-only / Slint Royalty-free / Slint Software terms; not MIT |
| Segoe UI, Malgun Gothic, Nirmala UI, Segoe UI Emoji | Installed Windows system fonts used in local experiments | [Microsoft font use and redistribution FAQ](https://learn.microsoft.com/en-us/typography/fonts/font-faq) · Font files stay on the local OS |

Local acquisition tools (aqtinstall, 7-Zip) and optional image conversion libraries are not GraphicsUI runtime dependencies.
Competition study does not imply permission to incorporate competitor implementations into GraphicsUI.
