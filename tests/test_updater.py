"""Updater against a simulated pedal with USB faults. Run: python tests/test_updater.py"""
import random
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import nexfoot_update as nu  # noqa: E402

BOOT = (ROOT / "recovery/protected-region.bin").read_bytes()


def make_image(seed, sectors=40):
    body = random.Random(seed).randbytes(sectors * nu.SECTOR - 16)
    return BOOT + body + b"\xff" * 16


class Pedal:
    def __init__(self, fail=lambda op, n: None):
        self.flash = bytearray(make_image(1).ljust(nu.FLASH_SIZE, b"\xa5"))
        self.fail, self.count, self.touched = fail, 0, set()

    def _usb(self, op):
        self.count += 1
        self.fail(op, self.count)

    def loader_online_device(self):
        return nu.LOADER_DEVICE_TYPE, nu.FLASH_ID

    def loader_flash_read(self, at, size):
        self._usb("read")
        return bytes(self.flash[at:at + size])

    def loader_flash_erase_sector(self, at):
        self._usb("erase")
        self.touched.add(at)
        self.flash[at:at + nu.SECTOR] = b"\xff" * nu.SECTOR

    def loader_flash_write(self, at, data):
        self.touched.add(at // nu.SECTOR * nu.SECTOR)
        # Like real flash, writing only clears bits; a fault may hit mid-write.
        half = len(data) // 2
        for i, b in enumerate(data[:half]):
            self.flash[at + i] &= b
        self._usb("write")
        for i, b in enumerate(data[half:], half):
            self.flash[at + i] &= b


def flaky(rate):
    rng = random.Random(7)

    def fail(op, n):
        if rng.random() < rate:
            raise OSError(31, "A device attached to the system is not functioning.")
    return fail


@mock.patch.object(nu.time, "sleep", lambda s: None)
class UpdaterTest(unittest.TestCase):
    def run_update(self, pedal, image):
        with tempfile.TemporaryDirectory() as folder:
            return nu.program(pedal, image, Path(folder) / "b.bin", progress=lambda *_: None)

    def test_updates_through_usb_faults(self):
        for rate in (0, 0.01, 0.05):
            pedal, image = Pedal(flaky(rate)), make_image(2)
            before = bytes(pedal.flash)
            self.assertTrue(self.run_update(pedal, image)["verified"])
            self.assertEqual(pedal.flash[:len(image)], image)
            self.assertEqual(pedal.flash[:nu.BOOT_END], before[:nu.BOOT_END])
            self.assertEqual(pedal.flash[nu.CODE_END:], before[nu.CODE_END:])
            self.assertGreaterEqual(min(pedal.touched), nu.BOOT_END)
            self.assertLess(max(pedal.touched), nu.CODE_END)

    def test_first_read_failing_is_retried(self):
        def fail(op, n):
            if n <= 3:
                raise OSError(31, "not functioning")
        nu.prepare_plan(Pedal(fail), make_image(2))

    def test_dead_usb_stops_before_writing(self):
        def fail(op, n):
            raise OSError(31, "not functioning")
        pedal = Pedal(fail)
        with self.assertRaises(OSError):
            self.run_update(pedal, make_image(2))
        self.assertFalse(pedal.touched)

    def test_dead_write_reports_recovery(self):
        def fail(op, n):
            if op == "write":
                raise OSError(31, "not functioning")
        with self.assertRaisesRegex(RuntimeError, "leave device in recovery"):
            self.run_update(Pedal(fail), make_image(2))

    def test_other_recovery_is_refused(self):
        pedal = Pedal()
        pedal.flash[100] ^= 1
        with self.assertRaisesRegex(RuntimeError, "incompatible"):
            self.run_update(pedal, make_image(2))
        self.assertFalse(pedal.touched)


if __name__ == "__main__":
    unittest.main()
