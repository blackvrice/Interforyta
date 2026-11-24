"""Negative control: CMake must reject modified SDK content before adding SDK targets."""
import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile

p = argparse.ArgumentParser(description=__doc__)
p.add_argument("--source", required=True, type=Path)
p.add_argument("--snapshot", required=True, type=Path)
p.add_argument("--scratch", required=True, type=Path)
p.add_argument("--cmake", required=True)
p.add_argument("--python", required=True)
p.add_argument("--generator", required=True)
p.add_argument("--platform", default="")
p.add_argument("--make-program", default="")
p.add_argument("--compatibility", action="store_true")
p.add_argument("--product-adapter", action="store_true")
a = p.parse_args()
source = a.source.resolve()
scratch = a.scratch.resolve()
if not scratch.is_relative_to(source / "out"):
    raise SystemExit("Negative-control scratch directory must be inside GraphicsUI/out")
scratch.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix="sdk-rejection-", dir=scratch) as directory:
    temporary = Path(directory).resolve()
    if not temporary.is_relative_to(source / "out"):
        raise SystemExit("Invalid scratch path")
    snapshot = temporary / "sdk"
    shutil.copytree(a.snapshot, snapshot)
    header = snapshot / "include/graphics/Device.hpp"
    with header.open("a", encoding="utf-8") as f:
        f.write("\n// Negative control: source differs from stable lock.\n")
    target = "GUI_BUILD_SDK_ADAPTER" if a.product_adapter else "GUI_BUILD_SDK_PROBE"
    command = [a.cmake, "-S", str(source), "-G", a.generator,
               "-DBUILD_TESTING=OFF", f"-D{target}=ON",
               f"-DPython3_EXECUTABLE={a.python}"]
    if a.platform:
        command.extend(["-A", a.platform])
    if a.make_program and not a.make_program.endswith("-NOTFOUND"):
        command.append(f"-DCMAKE_MAKE_PROGRAM={a.make_program}")
    if a.compatibility:
        command.append("-DGUI_SDK_COMPATIBILITY=ON")
    result = subprocess.run([*command, "-B", str(temporary / "build"), f"-DGUI_SDK_SOURCE={snapshot}"],
                            capture_output=True, encoding="utf-8", errors="replace", timeout=60)
    log = result.stdout + result.stderr
    if result.returncode == 0 or "SDK content mismatch" not in log or "Device.hpp" not in log:
        print(log)
        raise SystemExit("CMake did not reject the modified SDK for the expected reason")
    print("Expected rejection: changed SDK header blocked during CMake configuration; original snapshot preserved")
    if a.product_adapter:
        result = subprocess.run([*command, "-B", str(temporary / "compatibility-build"),
                                 f"-DGUI_SDK_SOURCE={a.snapshot}", "-DGUI_SDK_COMPATIBILITY=ON"],
                                capture_output=True, encoding="utf-8", errors="replace", timeout=60)
        log = result.stdout + result.stderr
        if result.returncode == 0 or "requires the stable snapshot" not in log:
            print(log)
            raise SystemExit("The product adapter did not explicitly reject compatibility mode")
        print("Expected rejection: product adapter refuses compatibility mode")
