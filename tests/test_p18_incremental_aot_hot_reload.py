#!/usr/bin/env python3
"""P18-12: gxmlc.py 상주 증분 AOT/Hot Reload(--serve-jsonl) 정확성·캐시 동치성·오류 롤백 단위 테스트."""

from __future__ import annotations

import hashlib
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
GXMLC = REPO_ROOT / "tools" / "gxmlc.py"
START_GXML = REPO_ROOT / "examples" / "ide" / "screens" / "start_screen.gxml"
START_GCSS = REPO_ROOT / "examples" / "ide" / "screens" / "start_screen.gcss"
START_MODEL = REPO_ROOT / "examples" / "ide" / "screens" / "start_screen.model.json"


def sha256_file(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


class TestIncrementalAotHotReload(unittest.TestCase):
    def test_clean_cached_and_serve_jsonl_produce_identical_outputs_and_preserve_last_good(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            gxml = root / "screen.gxml"
            gcss = root / "screen.gcss"
            model = root / "screen.model.json"
            gxml.write_bytes(START_GXML.read_bytes())
            gcss.write_bytes(START_GCSS.read_bytes())
            model.write_bytes(START_MODEL.read_bytes())

            clean_out = root / "clean.guir"
            clean_map = root / "clean.sourcemap.json"
            inc_out = root / "inc.guir"
            inc_map = root / "inc.sourcemap.json"
            cache_dir = root / "cache"

            # 1) Clean CLI 빌드
            r_clean = subprocess.run(
                [
                    sys.executable,
                    str(GXMLC),
                    "--compile-ir",
                    "--markup",
                    str(gxml),
                    "--style",
                    str(gcss),
                    "--model",
                    str(model),
                    "--output",
                    str(clean_out),
                    "--source-map",
                    str(clean_map),
                ],
                capture_output=True,
                text=True,
                check=True,
            )
            self.assertEqual(r_clean.returncode, 0)

            # 2) 상주 --serve-jsonl 워커 시작
            worker = subprocess.Popen(
                [sys.executable, str(GXMLC), "--serve-jsonl"],
                stdin=subprocess.PIPE,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                text=True,
                encoding="utf-8",
            )
            assert worker.stdin is not None and worker.stdout is not None

            def send(payload: dict) -> dict:
                worker.stdin.write(json.dumps(payload) + "\n")
                worker.stdin.flush()
                line = worker.stdout.readline()
                self.assertTrue(line, "Worker closed unexpectedly")
                return json.loads(line)

            try:
                base_req = {
                    "mode": "binary",
                    "markup": str(gxml),
                    "style": str(gcss),
                    "model": str(model),
                    "output": str(inc_out),
                    "source_map": str(inc_map),
                    "cache_dir": str(cache_dir),
                }

                # 2a) 첫 요청 (cache miss) -> clean 출력과 100% 바이트 일치
                res1 = send({"id": 1, **base_req})
                self.assertTrue(res1["ok"], res1)
                self.assertEqual(res1["cache_status"], "miss")
                self.assertEqual(sha256_file(inc_out), sha256_file(clean_out))
                last_good_bytes = inc_out.read_bytes()
                last_good_mtime = inc_out.stat().st_mtime_ns

                # 2b) No-op 재요청 -> cache hit & 출력 mtime 보존
                res2 = send({"id": 2, **base_req})
                self.assertTrue(res2["ok"], res2)
                self.assertEqual(res2["cache_status"], "hit")
                self.assertEqual(inc_out.stat().st_mtime_ns, last_good_mtime)

                # 2c) 스타일 수정 -> 정상 재컴파일 & 바이트 갱신
                orig_gcss_bytes = gcss.read_bytes()
                gcss.write_bytes(orig_gcss_bytes + b"\n#open-project { background-color: #10B981; }\n")
                res3 = send({"id": 3, **base_req})
                self.assertTrue(res3["ok"], res3)
                self.assertEqual(res3["cache_status"], "miss")
                good_after_style = inc_out.read_bytes()
                self.assertNotEqual(good_after_style, last_good_bytes)
                mtime_after_style = inc_out.stat().st_mtime_ns

                # 2d) 잘못된 GXML 입력 -> ok=False & 직전 정상(last good) 바이트 및 mtime 100% 보존
                orig_gxml_bytes = gxml.read_bytes()
                gxml.write_bytes(b'<Column id="broken"><Label text="unclosed"')
                res_bad_gxml = send({"id": 4, **base_req})
                self.assertFalse(res_bad_gxml["ok"])
                self.assertIn("error", res_bad_gxml)
                self.assertEqual(inc_out.read_bytes(), good_after_style)
                self.assertEqual(inc_out.stat().st_mtime_ns, mtime_after_style)

                # 2e) 정상 복구 + 잘못된 GCSS 입력 -> ok=False & last good 보존
                gxml.write_bytes(orig_gxml_bytes)
                gcss.write_bytes(b"#open-project { broken_prop: ??? }")
                res_bad_gcss = send({"id": 5, **base_req})
                self.assertFalse(res_bad_gcss["ok"])
                self.assertEqual(inc_out.read_bytes(), good_after_style)

                # 2f) 정상 복구 -> 직전 캐시 히트 복귀
                gcss.write_bytes(orig_gcss_bytes)
                res_recover = send({"id": 6, **base_req})
                self.assertTrue(res_recover["ok"], res_recover)
                self.assertEqual(res_recover["cache_status"], "hit")
                self.assertEqual(inc_out.read_bytes(), last_good_bytes)

                # 2g) 정상 종료
                res_end = send({"id": 7, "cmd": "shutdown"})
                self.assertTrue(res_end["ok"])
                self.assertTrue(res_end["shutdown"])
            finally:
                if worker.stdin:
                    worker.stdin.close()
                if worker.stdout:
                    worker.stdout.close()
                if worker.stderr:
                    worker.stderr.close()
                worker.wait(timeout=10)
            self.assertEqual(worker.returncode, 0)


if __name__ == "__main__":
    unittest.main()
