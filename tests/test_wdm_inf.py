"""The WDM test INF must never reach real hardware or lose its warnings."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

from verify_wdm_inf import InfError, validate  # noqa: E402


class WdmInfTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.sample = (ROOT / "packaging/wdm/WHPWDM.INF").read_text(encoding="ascii")

    def rejected(self, old, new):
        self.assertIn(old, self.sample)
        with self.assertRaises(InfError):
            validate(self.sample.replace(old, new))

    def test_current_file(self):
        validate(self.sample)

    def test_no_real_hardware(self):
        self.rejected("WHPWDM,*WHP0001", "WHPWDM,PCI\\VEN_1002&DEV_9644")
        self.rejected("[WHPWDM]\n",
                      "%Device%=WHPWDM,USB\\VID_04F9&PID_01FD\n\n[WHPWDM]\n")

    def test_not_a_boot_driver(self):
        self.rejected("StartType=3", "StartType=0")

    def test_no_extra_registry_lines(self):
        self.rejected("HKR,,DevLoader,,*ntkern",
                      "HKR,,DevLoader,,*ntkern\nHKLM,Software\\Test,Value,,1")

    def test_warnings_stay(self):
        self.rejected("TEST ONLY", "Release")
        self.rejected("NOT a display driver", "a driver")


if __name__ == "__main__":
    unittest.main()
