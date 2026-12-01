# SPDX-License-Identifier: MIT
"""Start the real UDP AFK suite just before its 32-bit millisecond clock wraps."""
import os
import subprocess
import sys
import time

now = int(time.monotonic() * 1000)
if sys.platform == "win32":
    import ctypes
    now = ctypes.windll.kernel32.GetTickCount()
env = dict(os.environ, OFP_CLOCK_OFFSET=str((2**32 - 1000 - now) % 2**32))
raise SystemExit(subprocess.run([sys.argv[1]], env=env).returncode)
