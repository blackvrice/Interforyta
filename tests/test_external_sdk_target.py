"""Build and verify independent GraphicsUI consumers of source and installed SDK targets."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile


NEGATIVE_CASES = {
    "missing_target": "requires an existing GraphicsSDK::Core target",
    "invalid_type": "requires a static GraphicsSDK::Core target",
    "second_target": "found a second GraphicsSDKCore target",
    "invalid_mode": "GUI_SDK_MODE must be SNAPSHOT or EXTERNAL",
    "snapshot_collision": "cannot coexist with an existing GraphicsSDK target",
    "snapshot_path": "cannot use GUI_SDK_SOURCE or GUI_SDK_COMPATIBILITY",
    "compatibility": "cannot use GUI_SDK_SOURCE or GUI_SDK_COMPATIBILITY",
    "invalid_version": "requires version 0.0.1",
    "unknown_version": "requires version 0.0.1",
    "research": "requires the product adapter without SDK research targets",
    "adapter_disabled": "requires the product adapter without SDK research targets",
}


def run(command, log_path, expected_error=None, timeout=120):
    try:
        with log_path.open("w", encoding="utf-8") as output:
            result = subprocess.run([str(item) for item in command], stdout=output,
                                    stderr=subprocess.STDOUT, timeout=timeout)
    except subprocess.TimeoutExpired as error:
        raise RuntimeError(f"{log_path}: command timed out after {timeout}s") from error
    log = log_path.read_text(encoding="utf-8", errors="replace")
    # CMake wraps diagnostic lines by terminal width.
    normalized = " ".join(log.split())
    if expected_error is None:
        ok = result.returncode == 0
    else:
        ok = result.returncode != 0 and expected_error in normalized
    if not ok:
        print(log)
        raise RuntimeError(f"{log_path.name}: exit={result.returncode}, expected={expected_error}")
    print(f"PASS {log_path.name}", flush=True)
    return log


def configure(args, run_dir, case, *options):
    build = run_dir / case
    query = build / ".cmake/api/v1/query"
    query.mkdir(parents=True)
    (query / "codemodel-v2").touch()
    command = [args.cmake, "-S", args.source / "tests/sdk-external-consumer", "-B", build,
               "-G", args.generator, f"-DGRAPHICSUI_SOURCE={args.source}",
               f"-DCONSUMER_CASE={case}"]
    if not args.generator.startswith("Visual Studio") and args.generator not in ("Ninja Multi-Config", "Xcode"):
        command.append(f"-DCMAKE_BUILD_TYPE={args.configuration}")
    if args.platform:
        command += ["-A", args.platform]
    if args.make_program and not args.make_program.endswith("-NOTFOUND"):
        command.append(f"-DCMAKE_MAKE_PROGRAM={args.make_program}")
    run(command + list(options), run_dir / f"configure-{case}.log",
        NEGATIVE_CASES.get(case))
    return build


def audit_link(build, configuration, artifact):
    """Verify the generated consumer link plan names the same single SDK archive."""
    reply = build / ".cmake/api/v1/reply"
    models = list(reply.glob("codemodel-v2-*.json"))
    if len(models) != 1:
        raise RuntimeError("Expected one CMake codemodel")
    model = json.loads(models[0].read_text(encoding="utf-8"))
    configs = [item for item in model["configurations"] if item["name"] == configuration]
    if len(configs) != 1:
        raise RuntimeError(f"No codemodel for {configuration}")
    targets = {item["name"]: item for item in configs[0]["targets"]}
    consumer = json.loads((reply / targets["external_sdk_consumer"]["jsonFile"]).read_text(encoding="utf-8"))
    renderer = json.loads((reply / targets["GraphicsUISdkRenderer"]["jsonFile"]).read_text(encoding="utf-8"))
    if "GraphicsSDKCore" in targets:
        sdk_target = json.loads((reply / targets["GraphicsSDKCore"]["jsonFile"]).read_text(encoding="utf-8"))
        if sdk_target["type"] != "STATIC_LIBRARY" or not any(
                (build / item["path"]).resolve() == artifact for item in sdk_target["artifacts"]):
            raise RuntimeError("Consumer source target does not match its SDK archive")
    link_libraries = [fragment["fragment"] for fragment in consumer["link"]["commandFragments"]
                      if fragment["role"] == "libraries"]
    # One SDK target can appear multiple times on some linkers; distinct archives are forbidden.
    sdk_fragments = [fragment for fragment in link_libraries
                     if artifact.name.lower() in fragment.lower()]
    if not sdk_fragments:
        raise RuntimeError(f"SDK archive absent from generated link plan: {link_libraries}")
    for fragment in sdk_fragments:
        path = Path(fragment.strip('"'))
        if not path.is_absolute():
            path = build / path
        if path.resolve() != artifact:
            raise RuntimeError(f"Unexpected SDK archive in link plan: {fragment}")
    if renderer["type"] != "STATIC_LIBRARY":
        raise RuntimeError("Adapter is not the expected static library")
    if (build / "graphicsui/_graphics_sdk").exists():
        raise RuntimeError("External mode configured a second SDK directory")
    return {"archive": str(artifact), "link_fragments": sdk_fragments,
            "source_target": "GraphicsSDKCore" in targets}


def build_consumer(args, run_dir, case, *options):
    if args.warp:
        options += ("-DCONSUMER_ENABLE_WARP=ON",)
    vulkan_modes = int(args.vulkan_hardware) + int(args.vulkan_software)
    if vulkan_modes:
        options += (f"-DGFX_VULKAN_HEADERS={args.vulkan_headers.resolve()}",)
        if args.vulkan_hardware:
            options += ("-DCONSUMER_ENABLE_VULKAN_HARDWARE=ON",)
        if args.vulkan_software:
            options += ("-DCONSUMER_ENABLE_VULKAN_SOFTWARE=ON",)
    targets = ["external_sdk_consumer"]
    if args.linux_glyphs:
        options += ("-DGUI_ENABLE_LINUX_GLYPHS=ON",)
        targets.append("external_sdk_linux_glyph_consumer")
    if args.context:
        options += ("-DCONSUMER_ENABLE_CONTEXT_TESTS=ON",)
        targets.append("external_sdk_context_consumer")
    if args.images:
        options += ("-DCONSUMER_ENABLE_IMAGE_TESTS=ON",)
        targets.append("external_sdk_image_consumer")
    if args.surface:
        options += ("-DCONSUMER_ENABLE_SURFACE_TESTS=ON",)
        targets.append("external_sdk_surface_consumer")
    if args.hardware:
        options += ("-DCONSUMER_ENABLE_HARDWARE_TESTS=ON",)
    build = configure(args, run_dir, case, *options)
    run([args.cmake, "--build", build, "--config", args.configuration,
         "--target", *targets, "--parallel", args.parallel],
        run_dir / f"build-{case}.log", timeout=600)
    artifact = Path((build / f"sdk-artifact-{args.configuration}.txt").read_text(encoding="utf-8").strip()).resolve()
    if not artifact.is_file():
        raise RuntimeError(f"SDK archive missing: {artifact}")
    audit = audit_link(build, args.configuration, artifact)
    ctest = Path(args.cmake).with_name("ctest.exe" if Path(args.cmake).suffix == ".exe" else "ctest")
    if not ctest.is_file():
        ctest = "ctest"
    log = run([ctest, "--test-dir", build, "-C", args.configuration, "-V", "--no-tests=error"],
              run_dir / f"test-{case}.log")
    identities = [line.split("provider fingerprint=", 1)[1].split()[0]
                  for line in log.splitlines() if "provider fingerprint=" in line]
    if len(identities) != 1 + int(args.warp) + vulkan_modes or len(set(identities)) != 1:
        raise RuntimeError(f"Unexpected consumer identity results: {identities}")
    audit["fingerprint"] = identities[0]
    audit["warp"] = args.warp
    if args.context:
        context_identities = [line.split("context_fingerprint=", 1)[1].split()[0]
                              for line in log.splitlines() if "context_fingerprint=" in line]
        if context_identities != identities[:1]:
            raise RuntimeError(f"Unexpected external context identity: {context_identities}")
        audit["external_context"] = True
    if args.images:
        image_identities = [line.split("image_fingerprint=", 1)[1].split()[0]
                            for line in log.splitlines() if "image_fingerprint=" in line]
        if image_identities != identities[:1] * (int(args.warp) + int(args.hardware) + vulkan_modes):
            raise RuntimeError(f"Unexpected external image identity: {image_identities}")
        audit["external_images"] = True
    if args.surface:
        surface_identities = [line.split("surface_fingerprint=", 1)[1].split()[0]
                              for line in log.splitlines() if "surface_fingerprint=" in line]
        if surface_identities != identities[:1] * (int(args.warp) + int(args.hardware) + vulkan_modes):
            raise RuntimeError(f"Unexpected external surface identity: {surface_identities}")
        audit["external_surface"] = True
    if args.linux_glyphs:
        glyph_ids = [line.split("glyph_fingerprint=", 1)[1].split()[0]
                     for line in log.splitlines() if "glyph_fingerprint=" in line]
        if glyph_ids != identities[:1] * vulkan_modes:
            raise RuntimeError(f"Unexpected external Linux glyph identity: {glyph_ids}")
        audit["linux_glyphs"] = True
    if args.hardware:
        audit["hardware"] = True
    if vulkan_modes:
        audit["vulkan_hardware"] = args.vulkan_hardware
        audit["vulkan_software"] = args.vulkan_software
    return build, audit


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", required=True, type=Path)
    parser.add_argument("--sdk-source", required=True, type=Path)
    parser.add_argument("--scratch", required=True, type=Path)
    parser.add_argument("--cmake", required=True)
    parser.add_argument("--generator", required=True)
    parser.add_argument("--platform", default="")
    parser.add_argument("--make-program", default="")
    parser.add_argument("--configuration", default="Release")
    parser.add_argument("--parallel", type=int, default=2)
    parser.add_argument("--warp", action="store_true")
    parser.add_argument("--context", action="store_true", help="Also verify the borrowed device contract on WARP")
    parser.add_argument("--images", action="store_true", help="Also verify DrawImage/external targets on WARP")
    parser.add_argument("--surface", action="store_true", help="Verify borrowed Win32/XCB swapchain targets")
    parser.add_argument("--hardware", action="store_true", help="Also run selected external images/surfaces on a physical D3D12 adapter")
    parser.add_argument("--vulkan-hardware", action="store_true", help="Run physical Vulkan validation fixtures")
    parser.add_argument("--vulkan-software", action="store_true", help="Run isolated software Vulkan validation fixtures")
    parser.add_argument("--vulkan-headers", type=Path, help="Reviewed SDK Vulkan-Headers checkout")
    parser.add_argument("--linux-glyphs", action="store_true", help="Enable and verify PangoFT2 Linux glyph provider")
    args = parser.parse_args()
    vulkan = args.vulkan_hardware or args.vulkan_software
    if args.linux_glyphs and (not sys.platform.startswith("linux") or not vulkan):
        parser.error("--linux-glyphs requires Linux Vulkan")
    if vulkan and (not args.vulkan_headers or not (args.vulkan_headers / "include/vulkan/vulkan_core.h").is_file()):
        parser.error("Vulkan requires --vulkan-headers")
    if args.surface and not ((os.name == "nt" and (args.warp or vulkan)) or (sys.platform.startswith("linux") and vulkan)):
        parser.error("--surface requires Windows GPU or Linux Vulkan/XCB mode")
    if args.hardware and (not args.warp or not (args.surface or args.images)):
        parser.error("--hardware requires --warp with --surface or --images")
    if args.images and not (args.warp or vulkan):
        parser.error("--images requires WARP or Vulkan")
    if args.context and not args.warp:
        parser.error("--context requires --warp")
    if args.warp and os.name != "nt":
        parser.error("--warp requires Windows")
    args.source = args.source.resolve()
    args.sdk_source = args.sdk_source.resolve()
    args.scratch = args.scratch.resolve()
    if not args.scratch.is_relative_to(args.source / "out"):
        raise ValueError("Scratch must be inside GraphicsUI/out")
    args.scratch.mkdir(parents=True, exist_ok=True)
    run_dir = Path(tempfile.mkdtemp(prefix="external-", dir=args.scratch))
    print(f"Results: {run_dir}", flush=True)
    for name in NEGATIVE_CASES:
        configure(args, run_dir, name)
    configure(args, run_dir, "core_only")
    source_build, source_audit = build_consumer(args, run_dir, "source", f"-DSDK_SOURCE={args.sdk_source}")
    prefix = run_dir / "installed-sdk"
    run([args.cmake, "--install", source_build / "consumer-sdk", "--config", args.configuration,
         "--prefix", prefix], run_dir / "install-sdk.log")
    _, package_audit = build_consumer(args, run_dir, "package", f"-DSDK_PREFIX={prefix}")
    if not source_audit["source_target"] or package_audit["source_target"]:
        raise RuntimeError("Source and installed SDK targets were not separated")
    if source_audit["fingerprint"] != package_audit["fingerprint"]:
        raise RuntimeError("Installed source fingerprint differs")
    if not Path(package_audit["archive"]).is_relative_to(prefix):
        raise RuntimeError("Package consumer did not link the separately installed archive")
    result = {"negative_configurations": sorted(NEGATIVE_CASES), "core_only_configure": True,
              "source": source_audit, "installed": package_audit}
    (run_dir / "summary.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(result, indent=2), flush=True)


if __name__ == "__main__":
    main()
