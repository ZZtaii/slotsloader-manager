#!/usr/bin/env python3
"""The Help pictures' integrity path, offline: runs the Manager's --guide-selftest (a good file, a tampered one, a wrong size, a tampered
cache file, the cache cleanup, online.json, the pack's list). usage: python guide_pics_test.py [<SF6_OVERDRIVE_Manager.exe>]; exit 0 = all ok."""
import os
import subprocess
import sys

exe = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..", "..", "..", "build", "SF6_OVERDRIVE_Manager.exe")
r = subprocess.run([exe, "--guide-selftest"], capture_output=True, text=True, timeout=120)
print(r.stdout)
sys.exit(0 if r.returncode == 0 and "FAIL" not in r.stdout and "all passed" in r.stdout else 1)
