"""Updater against a simulated pedal with USB faults. Run: python tests/test_updater.py"""
import random
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import mmp_updater  # noqa: E402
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

    def test_reinstall_rewrites_only_the_application(self):
        pedal, image = Pedal(), make_image(2)
        self.run_update(pedal, image)
        before, pedal.touched = bytes(pedal.flash), set()
        with tempfile.TemporaryDirectory() as folder:
            nu.program(pedal, image, Path(folder) / "b.bin", progress=lambda *_: None, rewrite=True)
        self.assertEqual(pedal.touched, set(range(nu.BOOT_END, len(image), nu.SECTOR)))
        self.assertEqual(bytes(pedal.flash), before)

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


class Conversation(unittest.TestCase):
    def talk(self, changed, answer, start=None, later=None):
        calls = []

        def update(*_, write, rewrite=False):
            calls.append((write, rewrite))
            if write and start:
                raise start
            return {"changedSectors": changed}
        with mock.patch.object(mmp_updater, "load_package", lambda p: ({"version": "v9"}, b"")), \
                mock.patch.object(mmp_updater, "wait_for_pedal"), \
                mock.patch.object(mmp_updater, "update", update), \
                mock.patch.object(mmp_updater, "wait_runtime", side_effect=later), \
                mock.patch.object(sys, "argv", ["updater"]), \
                mock.patch("builtins.input", return_value=answer) as asked, \
                mock.patch("builtins.print") as said:
            mmp_updater.main()
        return calls, asked.call_args.args[0], "\n".join(c.args[0] for c in said.call_args_list)

    def test_same_version_asks_before_reinstalling(self):
        calls, asked, said = self.talk(0, "")
        self.assertEqual(calls, [(False, False)])
        self.assertIn("again", asked)
        self.assertIn("Nothing was written", said)
        self.assertEqual(self.talk(0, "yes")[0], [(False, False), (True, True)])
        self.assertEqual(self.talk(5, "yes")[0], [(False, False), (True, False)])

    def test_pedal_that_does_not_restart_is_not_a_failed_install(self):
        missing = mmp_updater.NotRestarted("x")
        said = self.talk(5, "yes", start=missing)[2]
        self.assertIn("Press its power button", said)
        self.assertIn("Done.", said)
        said = self.talk(5, "yes", start=missing, later=missing)[2]
        self.assertIn("installed and verified, but I did not see", said)
        self.assertNotIn("Done.", said)


class Waiting(unittest.TestCase):
    def wait(self, misses):
        clock, looks = [0.0], [0]

        def look():
            looks[0] += 1
            if looks[0] <= misses:
                raise RuntimeError("expected one pedal, found 0")
            return mock.Mock()
        with mock.patch.object(mmp_updater, "open_uboot", look), \
                mock.patch.object(mmp_updater.time, "monotonic", lambda: clock[0]), \
                mock.patch.object(mmp_updater.time, "sleep", lambda s: clock.__setitem__(0, clock[0] + s)), \
                mock.patch("builtins.print") as said:
            mmp_updater.wait_for_pedal()
        return [call.args[0] for call in said.call_args_list]

    def test_help_appears_once_and_only_when_needed(self):
        self.assertEqual(self.wait(5), [])
        self.assertEqual(self.wait(60), [mmp_updater.NOT_FOUND_HELP])
        self.assertTrue(mmp_updater.NOT_FOUND_HELP.isascii())  # any Windows console


if __name__ == "__main__":
    unittest.main()
