"""Offline checks for the Vulkan 1.1 SDK color profile and its resolve math."""
import importlib.util
import math
from pathlib import Path
import struct
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("generator", ROOT / "tools/generate_vulkan_shaders.py")
generator = importlib.util.module_from_spec(spec)
spec.loader.exec_module(generator)


def module(*instructions):
    words = [0x07230203, 0x00010300, 0, 32, 0]
    for opcode, operands in instructions:
        words += [((len(operands) + 1) << 16) | opcode, *operands]
    return struct.pack(f"<{len(words)}I", *words)


def float32(value):
    return struct.unpack("<f", struct.pack("<f", value))[0]


def bits(value):
    return struct.unpack("<I", struct.pack("<f", value))[0]


class ShaderProfileTests(unittest.TestCase):
    def test_specialization_changes_only_unknown_non_depth_color_image(self):
        original = module((17, [1]), (25, [8, 12, 1, 2, 0, 0, 1, 0]))
        expected = module((17, [1]), (25, [8, 12, 1, 0, 0, 0, 1, 0]))
        self.assertEqual(generator.sdk_color_profile(original, specialize=True), expected)
        self.assertEqual(generator.sdk_color_profile(expected), expected)
        with self.assertRaises(ValueError):
            generator.sdk_color_profile(original)

    def test_other_image_types_rejected(self):
        for operands in ([8, 12, 1, 1, 0, 0, 1, 0], [8, 12, 2, 2, 0, 0, 1, 0],
                         [8, 12, 1, 2, 1, 0, 1, 0], [8, 12, 1, 2, 0, 1, 1, 0]):
            with self.subTest(operands=operands), self.assertRaises(ValueError):
                generator.sdk_color_profile(module((25, operands)), specialize=True)

    def test_unsupported_instructions_and_framing_rejected(self):
        for bad in (module((17, [50])), module((11, [1])), module((10, [1])),
                    module((17, [1]))[:-1], module((17, [1]))[:-4], b"bad"):
            with self.subTest(module=bad.hex()), self.assertRaises(ValueError):
                generator.sdk_color_profile(bad, specialize=True)

    def test_positive_sqrt_matches_half_plane_domain(self):
        # Mirrors the SPIR-V-only Newton arithmetic. All nonnegative binary16
        # values no greater than 1, including subnormal half values, become
        # normal float32 inputs except zero. GPU pixel oracles test the shader.
        max_ulp = 0
        for half in range(0x3c01):
            value = struct.unpack("<e", struct.pack("<H", half))[0]
            if value == 0:
                root = 0.0
            else:
                root = struct.unpack("<f", struct.pack("<I", (bits(value) >> 1) + 0x1fc00000))[0]
                for _ in range(4):
                    root = float32(0.5 * float32(root + float32(value / root)))
            max_ulp = max(max_ulp, abs(bits(root) - bits(math.sqrt(value))))
        self.assertLessEqual(max_ulp, 1)


if __name__ == "__main__":
    unittest.main()
