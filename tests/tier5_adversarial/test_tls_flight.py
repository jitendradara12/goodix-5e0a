"""Exercise production TLS flight framing on a real stream socket."""

import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


class TestTlsFlight(unittest.TestCase):
    @unittest.skipUnless(shutil.which(os.environ.get("CC", "cc")), "C compiler unavailable")
    def test_fragmentation_and_incomplete_flights(self):
        source = Path(__file__).with_name("test_tls_flight_c.c")
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / "test_tls_flight"
            subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra",
                            "-Werror", str(source), "-o", str(binary)], check=True)
            subprocess.run([str(binary)], check=True, timeout=5)
