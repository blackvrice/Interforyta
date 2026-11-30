"""P14-15: 증분 GXML/GCSS AOT 콘텐츠 캐시·depfile·소스맵·4후보 결정성 및 구 코퍼스 호환 계약 테스트."""

import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import unittest

ROOT = Path(__file__).resolve().parents[1]
GXMLC = ROOT / "tools" / "gxmlc.py"


LEGACY_GXML = """\
<Window xmlns="urn:graphics-ui:gxml" id="root" width="640" height="400">
  <Resource id="res-ink" type="color" value="#1e293b" />
  <StackPanel id="stack">
    <TextBlock id="title" text="{Binding title}" />
    <Button id="ok-btn" text="OK" onClick="submit" />
  </StackPanel>
</Window>
"""

EXTENDED_GXML = """\
<Window xmlns="urn:graphics-ui:gxml" id="root" width="800" height="500">
  <Resource id="res-ink" type="color" value="#1e293b" />
  <Toolbar id="tb" orientation="horizontal">
    <Button id="ok-btn" text="OK" onClick="submit" />
  </Toolbar>
  <StackPanel id="stack">
    <TextBlock id="title" text="{Binding title}" />
    <CodeEditor id="editor" text="{Binding code, Mode=TwoWay}" onChange="edit_code" />
  </StackPanel>
</Window>
"""

STYLE_V1 = """\
Window#root { background-color: #f8fafc; color: resource(res-ink); }
Button#ok-btn { background-color: #2563eb; }
"""

STYLE_V2 = """\
Window#root { background-color: #0f172a; color: resource(res-ink); }
Button#ok-btn { background-color: #38bdf8; }
"""

MODEL_V1 = {
    "format": 1,
    "fields": {
        "title": {"type": "text"},
        "code": {"type": "text"},
    },
    "commands": {
        "submit": {"argument": None},
        "edit_code": {"argument": "text", "writes": "code"},
    },
}

MODES = (
    ("--compile-core", "native", "view.hpp"),
    ("--compile-ir", "binary", "view.guir"),
    ("--compile-bytecode", "bytecode", "view.guib"),
    ("--compile-hybrid-header", "topology", "view_topo.hpp"),
    ("--compile-hybrid-data", "hybrid", "view.guih"),
)


def run_gxmlc(args):
    return subprocess.run(
        [sys.executable, str(GXMLC), *args],
        capture_output=True,
        text=True,
        encoding="utf-8",
        check=False,
    )


class TestP1415IncrementalAot(unittest.TestCase):
    def test_clean_noop_style_and_schema_incremental_cases(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            markup = root / "app.gxml"
            style = root / "app.gcss"
            model = root / "app.model.json"
            cache = root / "cache"
            out = root / "out"
            markup.write_text(LEGACY_GXML, encoding="utf-8", newline="\n")
            style.write_text(STYLE_V1, encoding="utf-8", newline="\n")
            model.write_text(json.dumps(MODEL_V1), encoding="utf-8", newline="\n")

            first_stats = {}
            first_hashes = {}
            first_topo_hash = None

            # 1) Clean build: 모든 5개 모드에서 cache miss + 산출물/소스맵/depfile 생성
            for flag, mode_name, filename in MODES:
                out_file = out / filename
                dep_file = out / f"{mode_name}.d"
                map_file = out / f"{mode_name}.map.json"
                res = run_gxmlc([
                    flag,
                    "--markup", str(markup),
                    "--style", str(style),
                    "--model", str(model),
                    "--output", str(out_file),
                    "--cache-dir", str(cache),
                    "--depfile", str(dep_file),
                    "--source-map", str(map_file),
                ])
                self.assertEqual(res.returncode, 0, res.stderr)
                self.assertIn("Core cache miss", res.stdout)
                self.assertTrue(out_file.is_file())
                self.assertTrue(dep_file.is_file())
                self.assertTrue(map_file.is_file())

                dep_text = dep_file.read_text(encoding="utf-8")
                self.assertIn("app.gxml", dep_text)
                self.assertIn("app.gcss", dep_text)
                self.assertIn("app.model.json", dep_text)
                self.assertIn("gxml_schema.py", dep_text)

                smap = json.loads(map_file.read_text(encoding="utf-8"))
                self.assertEqual(smap["format"], 1)
                self.assertEqual(smap["mode"], mode_name)
                self.assertEqual(smap["output"]["sha256"], hashlib.sha256(out_file.read_bytes()).hexdigest())
                self.assertGreaterEqual(len(smap["nodes"]), 4)
                if first_topo_hash is None:
                    first_topo_hash = smap["topology_hash"]
                else:
                    self.assertEqual(smap["topology_hash"], first_topo_hash)

                first_stats[mode_name] = (
                    out_file.stat().st_mtime_ns,
                    map_file.stat().st_mtime_ns,
                    dep_file.stat().st_mtime_ns,
                )
                first_hashes[mode_name] = smap["output"]["sha256"]

            # 2) No-op rebuild: cache hit + 모든 출력/소스맵/depfile mtime 불변
            time.sleep(0.02)
            for flag, mode_name, filename in MODES:
                out_file = out / filename
                dep_file = out / f"{mode_name}.d"
                map_file = out / f"{mode_name}.map.json"
                res = run_gxmlc([
                    flag,
                    "--markup", str(markup),
                    "--style", str(style),
                    "--model", str(model),
                    "--output", str(out_file),
                    "--cache-dir", str(cache),
                    "--depfile", str(dep_file),
                    "--source-map", str(map_file),
                ])
                self.assertEqual(res.returncode, 0, res.stderr)
                self.assertIn("Core cache hit", res.stdout)
                self.assertEqual(
                    (out_file.stat().st_mtime_ns, map_file.stat().st_mtime_ns, dep_file.stat().st_mtime_ns),
                    first_stats[mode_name],
                )

            # 3) Style-only change: topology(.hpp) 바이트/mtime 불변, 데이터/네이티브 후보는 결정적 갱신
            time.sleep(0.02)
            style.write_text(STYLE_V2, encoding="utf-8", newline="\n")
            for flag, mode_name, filename in MODES:
                out_file = out / filename
                map_file = out / f"{mode_name}.map.json"
                res = run_gxmlc([
                    flag,
                    "--markup", str(markup),
                    "--style", str(style),
                    "--model", str(model),
                    "--output", str(out_file),
                    "--cache-dir", str(cache),
                    "--source-map", str(map_file),
                ])
                self.assertEqual(res.returncode, 0, res.stderr)
                smap = json.loads(map_file.read_text(encoding="utf-8"))
                self.assertEqual(smap["topology_hash"], first_topo_hash)
                if mode_name == "topology":
                    # Hybrid 토폴로지 헤더는 스타일 변경에도 바이트·mtime이 전혀 바뀌지 않는다.
                    self.assertEqual(smap["output"]["sha256"], first_hashes["topology"])
                    self.assertEqual(out_file.stat().st_mtime_ns, first_stats["topology"][0])
                else:
                    self.assertNotEqual(smap["output"]["sha256"], first_hashes[mode_name])

            # 4) Structure/Schema change (확장 컨트롤 추가): topology_hash 변경 + 모든 후보 갱신
            markup.write_text(EXTENDED_GXML, encoding="utf-8", newline="\n")
            res = run_gxmlc([
                "--compile-hybrid-header",
                "--markup", str(markup),
                "--style", str(style),
                "--model", str(model),
                "--output", str(out / "view_topo.hpp"),
                "--cache-dir", str(cache),
                "--source-map", str(out / "topology.map.json"),
            ])
            self.assertEqual(res.returncode, 0, res.stderr)
            ext_map = json.loads((out / "topology.map.json").read_text(encoding="utf-8"))
            self.assertNotEqual(ext_map["topology_hash"], first_topo_hash)

    def test_determinism_and_corrupt_cache_recovery(self):
        with tempfile.TemporaryDirectory() as tmp1, tempfile.TemporaryDirectory() as tmp2:
            outputs = []
            for base in (Path(tmp1), Path(tmp2)):
                m = base / "doc.gxml"
                s = base / "doc.gcss"
                md = base / "doc.model.json"
                m.write_text(EXTENDED_GXML, encoding="utf-8", newline="\n")
                s.write_text(STYLE_V1, encoding="utf-8", newline="\n")
                md.write_text(json.dumps(MODEL_V1), encoding="utf-8", newline="\n")
                run_hashes = {}
                for flag, mode_name, filename in MODES:
                    o = base / filename
                    sm = base / f"{mode_name}.map.json"
                    res = run_gxmlc([
                        flag,
                        "--markup", str(m),
                        "--style", str(s),
                        "--model", str(md),
                        "--output", str(o),
                        "--source-map", str(sm),
                    ])
                    self.assertEqual(res.returncode, 0, res.stderr)
                    run_hashes[mode_name] = (o.read_bytes(), sm.read_bytes())
                outputs.append(run_hashes)
            # 서로 다른 디렉터리에서 빌드해도 5개 산출물과 소스맵이 100% 바이트 일치한다.
            self.assertEqual(outputs[0], outputs[1])

            # 손상된 캐시 파일 복구 검증
            base = Path(tmp1)
            cache = base / "corrupt_cache"
            out_ir = base / "recover.guir"
            r1 = run_gxmlc([
                "--compile-ir",
                "--markup", str(base / "doc.gxml"),
                "--style", str(base / "doc.gcss"),
                "--model", str(base / "doc.model.json"),
                "--output", str(out_ir),
                "--cache-dir", str(cache),
            ])
            self.assertEqual(r1.returncode, 0, r1.stderr)
            good_bytes = out_ir.read_bytes()
            cache_files = list(cache.glob("*.cache"))
            self.assertEqual(len(cache_files), 1)
            # 캐시 바이트 변조
            raw = bytearray(cache_files[0].read_bytes())
            raw[-1] ^= 0xFF
            cache_files[0].write_bytes(bytes(raw))

            r2 = run_gxmlc([
                "--compile-ir",
                "--markup", str(base / "doc.gxml"),
                "--style", str(base / "doc.gcss"),
                "--model", str(base / "doc.model.json"),
                "--output", str(out_ir),
                "--cache-dir", str(cache),
            ])
            self.assertEqual(r2.returncode, 0, r2.stderr)
            self.assertIn("Core cache miss", r2.stdout)
            self.assertEqual(out_ir.read_bytes(), good_bytes)


if __name__ == "__main__":
    unittest.main()
