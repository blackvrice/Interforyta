# External dependencies

GraphicsUI's own source is MIT. This does not relicense external code, tools, fonts or binaries.
No competitor library source or binary is vendored in the tracked Core/fixture headers.
Dependencies live under ignored `.deps/`; an application distributor must retain the relevant upstream notices.

| Dependency | Research use | Upstream terms / notice |
|---|---|---|
| GraphicsSDK 0.0.1 | isolated public-API probe | [MIT at pinned source](https://github.com/blackvrice/GraphicsSDK/blob/9ae01bb7cd7d5dae23f1064b20ee6641e0117848/LICENSE) |
| Dear ImGui 1.92.1 | competitor + official Win32/OpenGL2 backends | [MIT](https://github.com/ocornut/imgui/blob/v1.92.1/LICENSE.txt); upstream embedded stb notices apply |
| RmlUi 6.1 | competitor + official backend | [license files](https://github.com/mikke89/RmlUi/tree/6.1); third-party container notices remain upstream |
| FreeType 2.13.3 | RmlUi font engine | [FTL/GPL terms](https://github.com/freetype/freetype/blob/VER-2-13-3/docs/LICENSE.TXT) |
| Qt 6.8.3 | competitor executable only | [Qt licensing](https://doc.qt.io/qt-6.8/licensing.html); check each distributed module's LGPL/GPL/commercial terms |
| Slint 1.13.1 | competitor generated C++ and runtime | [upstream license options](https://github.com/slint-ui/slint/tree/v1.13.1): GPL-3.0-only / Slint Royalty-free / Slint Software terms; not MIT |
| Malgun Gothic | installed system font used by local experiments | Microsoft system font; font files are not included or redistributed |

Local acquisition tools (aqtinstall, 7-Zip) and optional image conversion libraries are not GraphicsUI runtime dependencies.
Competition study does not imply permission to incorporate competitor implementations into GraphicsUI.
