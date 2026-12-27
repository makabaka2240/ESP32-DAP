"""Run with python3 -m unittest discover -s tests on a host with a C compiler."""
from pathlib import Path
import re
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class HostTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.work = Path(temp.name)

    def test_edap(self):
        # Only packet size is needed from the hardware-specific DAP configuration.
        config = (ROOT / "config/DAP_config.h").read_text()
        size = re.search(r"^#define DAP_PACKET_SIZE\s+\d+U?", config, re.M).group()
        (self.work / "DAP_config.h").write_text(size + "\n")
        protocol = ROOT / "driver/tcp_dap"
        subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror",
                        "-I", self.work, "-I", protocol, ROOT / "tests/test_edap.c",
                        protocol / "edap_protocol.c", "-o", self.work / "edap"], check=True)
        subprocess.run([self.work / "edap"], check=True)

    def test_access_point_limits(self):
        for ssid, password, valid in [(1, 8, True), (32, 63, True), (0, 8, False),
                                      (33, 8, False), (8, 0, False), (8, 7, False),
                                      (8, 64, False)]:
            with self.subTest(ssid=ssid, password=password):
                (self.work / "sdkconfig.h").write_text(
                    '#define CONFIG_DAP_ENABLE_WIFI 1\n'
                    f'#define CONFIG_DAP_AP_SSID "{"S" * ssid}"\n'
                    f'#define CONFIG_DAP_AP_PASSWORD "{"P" * password}"\n')
                result = subprocess.run(["cc", "-std=c11", "-fsyntax-only", "-I",
                                         self.work, "-x", "c", ROOT / "config/wifi_config.h"],
                                        capture_output=True, text=True)
                self.assertEqual(result.returncode == 0, valid, result.stderr)
                if not valid:
                    self.assertIn("ESP32-DAP:", result.stderr)
