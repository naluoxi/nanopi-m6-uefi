# SPDX-License-Identifier: BSD-2-Clause-Patent
import shutil
import subprocess
import unittest
from pathlib import Path

GENERATOR = Path(__file__).resolve().parents[1] / "build/grub-menu.sh"


class GrubMenu(unittest.TestCase):
    def test_media_and_profiles(self):
        for medium in ("iso", "emmc"):
            for profile in ("core", "desktop"):
                with self.subTest(medium=medium, profile=profile):
                    config = subprocess.check_output(
                        ["bash", GENERATOR, medium, profile], text=True)
                    if shutil.which("grub-script-check"):
                        subprocess.run(["grub-script-check"], input=config, text=True, check=True)
                    self.assertIn("set timeout=5\n", config)
                    self.assertIn("set default=0\n", config)
                    self.assertIn("Command Line", config.split("menuentry")[1])
                    self.assertEqual(config.count("recovery.desktop=1"), 3 if profile == "desktop" else 0)
                    self.assertEqual("XFCE" in config, profile == "desktop")
                    lines = [s.strip() for s in config.splitlines() if s.strip().startswith("if linux ")]
                    self.assertEqual(len(lines), 10 if profile == "desktop" else 7)
                    for line in lines:
                        for flag in ("nopersistence", "noresume", "systemd.gpt_auto=no",
                                     "rd.systemd.gpt_auto=no", "fsck.mode=skip"):
                            self.assertIn(flag, line.split())
                        self.assertIn("live-media=/dev/disk/by-" +
                                      ("partuuid/" if medium == "emmc" else "label/"), line)
                    self.assertIn("if fwsetup --is-supported", config)
                    self.assertIn("break=mount", config)
                    self.assertIn("systemd.mask=ssh.socket", config)


if __name__ == "__main__":
    unittest.main()
