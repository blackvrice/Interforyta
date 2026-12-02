#!/usr/bin/env python3
"""P11-19 (P11-09 원인 분리): GraphicsSDK를 거치지 않는 순수 Win32/DXGI/D3D12 ResizeBuffers 400회
2GPU x 5모드(Validation OFF, CPU Debug Only, Full GBV, GBV State-Tracking OFF, FLIP_DISCARD Full GBV)
대조 프로브 빌더·실행기 및 불변 증거 생성기.
"""

from __future__ import annotations

import argparse
import datetime as dt
import json
import platform
import re
import subprocess
from pathlib import Path

VCVARS_BAT = r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"

PROBE_CPP = r"""// P11-19: GraphicsSDK 없는 순수 Win32/DXGI/D3D12 ResizeBuffers 400회 원인 분리 프로브.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <d3d12.h>
#include <d3d12sdklayers.h>
#include <dxgi1_6.h>
#include <psapi.h>
#include <wrl/client.h>

#include <array>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace {

double queryPrivateMiB() {
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    pmc.cb = sizeof(pmc);
    if (!GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc))) {
        return 0.0;
    }
    return static_cast<double>(pmc.PrivateUsage) / (1024.0 * 1024.0);
}

std::string narrow(const wchar_t* w) {
    if (!w) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string s(static_cast<std::size_t>(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n - 1, nullptr, nullptr);
    return s;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    const UINT adapter_idx = static_cast<UINT>(std::stoul(argv[1]));
    const std::string_view mode(argv[2]);

    const bool use_debug = (mode != "off");
    const bool use_gbv = (mode == "full_gbv" || mode == "gbv_no_tracking" || mode == "flip_discard_full_gbv");
    const bool disable_state_tracking = (mode == "gbv_no_tracking");
    const DXGI_SWAP_EFFECT swap_effect =
        (mode == "flip_discard_full_gbv") ? DXGI_SWAP_EFFECT_FLIP_DISCARD : DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;

    if (use_debug) {
        ComPtr<ID3D12Debug> debug;
        if (FAILED(D3D12GetDebugInterface(IID_PPV_ARGS(&debug)))) return 1;
        debug->EnableDebugLayer();
        if (use_gbv) {
            ComPtr<ID3D12Debug1> debug1;
            if (SUCCEEDED(debug.As(&debug1))) debug1->SetEnableGPUBasedValidation(TRUE);
            if (disable_state_tracking) {
                ComPtr<ID3D12Debug2> debug2;
                if (SUCCEEDED(debug.As(&debug2))) {
                    debug2->SetGPUBasedValidationFlags(D3D12_GPU_BASED_VALIDATION_FLAGS_DISABLE_STATE_TRACKING);
                }
            }
        }
    }

    ComPtr<IDXGIFactory6> factory;
    if (FAILED(CreateDXGIFactory2(use_debug ? DXGI_CREATE_FACTORY_DEBUG : 0, IID_PPV_ARGS(&factory)))) return 1;

    std::vector<ComPtr<IDXGIAdapter1>> hw_adapters;
    for (UINT i = 0;; ++i) {
        ComPtr<IDXGIAdapter1> ad;
        if (factory->EnumAdapterByGpuPreference(i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&ad)) == DXGI_ERROR_NOT_FOUND) break;
        DXGI_ADAPTER_DESC1 d{};
        ad->GetDesc1(&d);
        if ((d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) == 0) hw_adapters.push_back(ad);
    }
    if (adapter_idx >= hw_adapters.size()) {
        std::cout << "SKIP adapter_index=" << adapter_idx << "\n";
        return 0;
    }

    DXGI_ADAPTER_DESC1 ad_desc{};
    hw_adapters[adapter_idx]->GetDesc1(&ad_desc);
    const std::string ad_name = narrow(ad_desc.Description);

    ComPtr<ID3D12Device> device;
    if (FAILED(D3D12CreateDevice(hw_adapters[adapter_idx].Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)))) return 1;

    D3D12_COMMAND_QUEUE_DESC qdesc{};
    qdesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    ComPtr<ID3D12CommandQueue> queue;
    if (FAILED(device->CreateCommandQueue(&qdesc, IID_PPV_ARGS(&queue)))) return 1;

    ComPtr<ID3D12Fence> fence;
    if (FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)))) return 1;
    HANDLE fence_event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    UINT64 fence_val = 0;
    auto waitIdle = [&]() {
        ++fence_val;
        queue->Signal(fence.Get(), fence_val);
        if (fence->GetCompletedValue() < fence_val) {
            fence->SetEventOnCompletion(fence_val, fence_event);
            WaitForSingleObject(fence_event, INFINITE);
        }
    };

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"P1109NativeResizeProbeWnd";
    RegisterClassExW(&wc);
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Probe", WS_OVERLAPPEDWINDOW, 0, 0, 512, 384, nullptr, nullptr, wc.hInstance, nullptr);
    if (!hwnd) return 1;

    DXGI_SWAP_CHAIN_DESC1 sc_desc{};
    sc_desc.Width = 512;
    sc_desc.Height = 384;
    sc_desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sc_desc.SampleDesc.Count = 1;
    sc_desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sc_desc.BufferCount = 2;
    sc_desc.SwapEffect = swap_effect;
    sc_desc.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;

    ComPtr<IDXGISwapChain1> sc1;
    if (FAILED(factory->CreateSwapChainForHwnd(queue.Get(), hwnd, &sc_desc, nullptr, nullptr, &sc1))) return 1;
    ComPtr<IDXGISwapChain3> sc;
    sc1.As(&sc);

    const std::array<std::pair<UINT, UINT>, 3> extents = {{{512, 384}, {576, 424}, {328, 190}}};
    double priv_40 = 0.0, priv_400 = 0.0;
    for (int i = 1; i <= 400; ++i) {
        const auto [w, h] = extents[static_cast<std::size_t>(i % 3)];
        waitIdle();
        if (FAILED(sc->ResizeBuffers(2, w, h, DXGI_FORMAT_R8G8B8A8_UNORM, sc_desc.Flags))) return 1;
        for (UINT b = 0; b < 2; ++b) {
            ComPtr<ID3D12Resource> buf;
            if (FAILED(sc->GetBuffer(b, IID_PPV_ARGS(&buf)))) return 1;
        }
        if (i == 40) priv_40 = queryPrivateMiB();
        if (i == 400) priv_400 = queryPrivateMiB();
    }

    waitIdle();
    sc.Reset();
    DestroyWindow(hwnd);
    CloseHandle(fence_event);

    std::cout << std::fixed << std::setprecision(2)
              << "NATIVE_RESIZE_PROBE PASS adapter=\"" << ad_name << "\""
              << " mode=" << mode
              << " priv_40_mib=" << priv_40
              << " priv_400_mib=" << priv_400
              << " delta_mib=" << (priv_400 - priv_40) << "\n";
    return 0;
}
"""

LINE_RE = re.compile(
    r'NATIVE_RESIZE_PROBE PASS adapter="([^"]+)" mode=(\S+) priv_40_mib=([0-9.-]+) priv_400_mib=([0-9.-]+) delta_mib=([0-9.-]+)'
)


def git_head_sha(repo_root: Path) -> str:
    try:
        r = subprocess.run(["git", "rev-parse", "HEAD"], cwd=repo_root, capture_output=True, text=True, check=True)
        return r.stdout.strip()
    except Exception:
        return "unknown"


def main() -> int:
    parser = argparse.ArgumentParser(description="Run P11-19 pure native D3D12 ResizeBuffers isolation matrix")
    parser.add_argument("--work-dir", default="out/p11-19-native-isolation")
    parser.add_argument("--out-dir", default="benchmarks/results/phase11/2026-12-02/p11-09-native-isolation-01")
    args = parser.parse_args()

    repo_root = Path(__file__).resolve().parent.parent
    work_dir = (repo_root / args.work_dir).resolve()
    out_dir = (repo_root / args.out_dir).resolve()
    work_dir.mkdir(parents=True, exist_ok=True)
    out_dir.mkdir(parents=True, exist_ok=True)

    cpp_path = work_dir / "native_resize_isolation.cpp"
    exe_path = work_dir / "native_resize_isolation.exe"
    cpp_path.write_text(PROBE_CPP, encoding="utf-8", newline="\n")

    bat_path = work_dir / "build.bat"
    bat_path.write_text(
        "@echo off\r\n"
        f'call "{VCVARS_BAT}" >nul\r\n'
        "cl /nologo /EHsc /O2 /std:c++latest /utf-8 native_resize_isolation.cpp /Fe:native_resize_isolation.exe d3d12.lib dxgi.lib user32.lib psapi.lib\r\n",
        encoding="utf-8",
    )
    subprocess.run(["cmd", "/c", str(bat_path)], cwd=work_dir, check=True)

    modes = ("off", "cpu_debug", "full_gbv", "gbv_no_tracking", "flip_discard_full_gbv")
    records: list[dict] = []
    for ad in (0, 1):
        for mode in modes:
            proc = subprocess.run(
                [str(exe_path), str(ad), mode],
                cwd=work_dir,
                capture_output=True,
                text=True,
                timeout=60,
                check=True,
            )
            if proc.stdout.strip().startswith("SKIP"):
                break
            m = LINE_RE.search(proc.stdout)
            if not m:
                raise RuntimeError(f"Unexpected output for adapter={ad} mode={mode}: {proc.stdout}")
            rec = {
                "adapter_index": ad,
                "adapter": m.group(1),
                "mode": m.group(2),
                "priv_40_mib": float(m.group(3)),
                "priv_400_mib": float(m.group(4)),
                "delta_mib": float(m.group(5)),
            }
            records.append(rec)
            print(f"[P11-19] {rec['adapter']} | {rec['mode']:22s} | 40->400: {rec['priv_40_mib']:.2f}->{rec['priv_400_mib']:.2f} MiB (delta={rec['delta_mib']:+.2f} MiB)")

    manifest = {
        "schema_version": 1,
        "task_id": "P11-19",
        "parent_task_id": "P11-09",
        "recorded_at_utc": dt.datetime.now(dt.timezone.utc).isoformat(),
        "git_head": git_head_sha(repo_root),
        "environment": {
            "os": platform.platform(),
            "machine": platform.machine(),
            "sdk_used": False,
            "resizes": 400,
            "extents": [[512, 384], [576, 424], [328, 190]],
        },
        "records": records,
    }
    manifest_path = out_dir / "native_resize_isolation_manifest.json"
    manifest_path.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")

    lines = [
        "# P11-19 (P11-09 원인 분리) 순수 Win32/DXGI/D3D12 ResizeBuffers 400회 대조 요약",
        "",
        f"- **기록 시각(UTC):** `{manifest['recorded_at_utc']}`",
        f"- **Git HEAD:** `{manifest['git_head']}`",
        f"- **환경:** `{manifest['environment']['os']}` (GraphicsSDK 미사용 순수 네이티브 Win32/D3D12, 400회 전환)",
        "",
        "| 물리 GPU | 모드 | 40회 PrivateUsage (MiB) | 400회 PrivateUsage (MiB) | 증가량 (MiB) |",
        "|---|---|---:|---:|---:|",
    ]
    for r in records:
        lines.append(
            f"| {r['adapter']} | `{r['mode']}` | {r['priv_40_mib']:.2f} | {r['priv_400_mib']:.2f} | **{r['delta_mib']:+.2f}** |"
        )
    summary_path = out_dir / "SUMMARY.md"
    summary_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"[P11-19] Wrote {manifest_path} and {summary_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
