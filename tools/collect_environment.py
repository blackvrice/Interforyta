import argparse
import datetime
import json
import os
import platform
import subprocess
from pathlib import Path

p = argparse.ArgumentParser()
p.add_argument("output", type=Path)
a = p.parse_args()
def command(args):
    try:
        r = subprocess.run(args, capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=30)
        return {"exit_code": r.returncode, "stdout": r.stdout.strip(), "stderr": r.stderr.strip()}
    except (OSError, subprocess.TimeoutExpired) as e:
        return {"exit_code": None, "error": str(e)}

data = {"schema_version": 1, "captured_at": datetime.datetime.now(datetime.timezone.utc).isoformat(),
        "os": platform.platform(), "architecture": platform.machine(), "python": platform.python_version(),
        "cpu": platform.processor() or os.environ.get("PROCESSOR_IDENTIFIER"), "logical_cpus": os.cpu_count(),
        "gpu": None, "ram_bytes": None, "limitations": [],
        "cmake": command(["cmake", "--version"]), "git": command(["git", "--version"])}
if os.name == "nt":
    script = "$ErrorActionPreference='Stop'; @{ cpu=(Get-CimInstance Win32_Processor | Select-Object Name); gpu=@(Get-CimInstance Win32_VideoController | Select-Object Name,DriverVersion); ram_bytes=(Get-CimInstance Win32_ComputerSystem).TotalPhysicalMemory } | ConvertTo-Json -Depth 5 -Compress"
    result = command(["powershell", "-NoProfile", "-Command", script])
    if result.get("exit_code") == 0:
        data.update(json.loads(result["stdout"]))
    else:
        data["limitations"].append("Windows hardware inventory unavailable")
        data["hardware_inventory_error"] = result
a.output.parent.mkdir(parents=True, exist_ok=True)
a.output.write_text(json.dumps(data, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
print(a.output)
