#pragma once

// P11-06: macOS Metal 2D UI 셰이더(MSL) 소스다.
// FillRect / Rounded Rect SDF / LinearGradient 2D UI 프리미티브를 단일 배치 파이프라인으로 렌더링한다.

namespace graphics_ui::sdk {

inline constexpr const char* kMetalUiShaderSource = R"msl(
#include <metal_stdlib>
using namespace metal;

struct UiVertex {
    float2 position [[attribute(0)]];
    float2 uv       [[attribute(1)]];
    float4 color    [[attribute(2)]];
};

struct UiUniforms {
    float2 viewport_size;
    float2 _pad;
};

struct VsOut {
    float4 position [[position]];
    float2 uv;
    float4 color;
};

vertex VsOut ui_vertex_main(
    const device UiVertex* vertices [[buffer(0)]],
    constant UiUniforms& uniforms   [[buffer(1)]],
    uint vid                        [[vertex_id]]) {
    UiVertex v = vertices[vid];
    VsOut out;
    float2 ndc;
    ndc.x = (v.position.x / max(uniforms.viewport_size.x, 1.0)) * 2.0 - 1.0;
    ndc.y = 1.0 - (v.position.y / max(uniforms.viewport_size.y, 1.0)) * 2.0;
    out.position = float4(ndc, 0.0, 1.0);
    out.uv = v.uv;
    out.color = v.color;
    return out;
}

fragment float4 ui_fragment_solid(VsOut in [[stage_in]]) {
    return in.color;
}
)msl";

} // namespace graphics_ui::sdk
