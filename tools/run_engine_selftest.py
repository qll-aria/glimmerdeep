#!/usr/bin/env python3
"""
Glimmerdeep (萤渊) — One-command ARM64 C++ engine self-test runner on a connected RP6 device.

What it does:
  1. Cross-compiles tools/engine_selftest.cpp + its pure C++ module dependencies with the Android NDK clang++,
     FORCING asserts ON via -UNDEBUG (so -DNDEBUG can never turn tests into no-ops) and -Wall -Wextra -Wunused -Werror.
  2. Pushes ONLY the standalone test binary into /data/local/tmp/gd_selftest_gate_bin (shell temp dir).
  3. Refuses to run if the game process (com.rp6.glimmerdeep) is currently running.
  4. Records SHA-256 (or size listing fallback) of the REAL game save directory via run-as before & after,
     and verifies the test never touched real saves. Test save files go ONLY to /data/local/tmp/gd_engine_test_saves.
  5. Always removes its own temporary binary and test save folder in /data/local/tmp in a `finally` block.

What it NEVER does:
  - Never runs `adb install` or `adb uninstall`.
  - Never force-stops, launches, or writes to /data/data/com.rp6.glimmerdeep/files/.
  - Never requires root.

Usage:
    python tools/run_engine_selftest.py
Exit codes:
    0 = all 6 suites passed and real game saves untouched
    1 = build/test/assert failure or real save directory changed
    2 = environment / device precondition error (no device, game running, NDK missing, etc.)
"""

from __future__ import annotations

import os
import platform
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

PKG = "com.rp6.glimmerdeep"
REMOTE_BIN = "/data/local/tmp/gd_selftest_gate_bin"
REMOTE_TEST_SAVES = "/data/local/tmp/gd_engine_test_saves"

# Module sources needed to link engine_selftest.cpp (pure logic + Android AAsset hooks in level.cpp).
SELFTEST_SOURCES = [
    "tools/engine_selftest.cpp",
    "app/src/main/cpp/engine/physics/physics_world.cpp",
    "app/src/main/cpp/game/data/content_registry.cpp",
    "app/src/main/cpp/game/data/player_data.cpp",
    "app/src/main/cpp/game/world/save_manager.cpp",
    "app/src/main/cpp/level.cpp",
]


def die(msg: str, code: int = 2) -> "NoReturn":
    print(f"[SELFTEST-ERROR] {msg}", file=sys.stderr)
    sys.exit(code)


def run(cmd: list[str], **kwargs) -> subprocess.CompletedProcess:
    return subprocess.run(cmd, capture_output=True, text=True, errors="replace", **kwargs)


def find_ndk_clang() -> tuple[Path, Path]:
    ndk_root = os.environ.get("ANDROID_NDK_HOME") or os.environ.get("ANDROID_NDK")
    candidates: list[Path] = []
    if ndk_root:
        candidates.append(Path(ndk_root))
    sdk = os.environ.get("ANDROID_HOME") or os.environ.get("ANDROID_SDK_ROOT")
    if sdk:
        ndk_dir = Path(sdk) / "ndk"
        if ndk_dir.is_dir():
            candidates.extend(sorted(ndk_dir.iterdir(), reverse=True))
    default_ndk = Path(r"C:\Users\26776\AppData\Local\Android\Sdk\ndk")
    if default_ndk.is_dir():
        candidates.extend(sorted(default_ndk.iterdir(), reverse=True))

    sysname = platform.system().lower()
    host_tag = "windows-x86_64" if sysname.startswith("win") else ("darwin-x86_64" if sysname == "darwin" else "linux-x86_64")

    for ndk in candidates:
        if not ndk.is_dir():
            continue
        prebuilt = ndk / "toolchains" / "llvm" / "prebuilt" / host_tag
        clang = prebuilt / "bin" / ("clang++.exe" if host_tag.startswith("windows") else "clang++")
        sysroot = prebuilt / "sysroot"
        if clang.is_file() and sysroot.is_dir():
            return clang, sysroot
    die("Android NDK clang++ not found. Set ANDROID_HOME or ANDROID_NDK_HOME.", code=2)


def find_adb() -> Path:
    w = shutil.which("adb")
    if w:
        return Path(w)
    sdk = os.environ.get("ANDROID_HOME") or os.environ.get("ANDROID_SDK_ROOT")
    if sdk:
        p = Path(sdk) / "platform-tools" / ("adb.exe" if platform.system().lower().startswith("win") else "adb")
        if p.is_file():
            return p
    default_adb = Path(r"C:\Users\26776\AppData\Local\Android\Sdk\platform-tools\adb.exe")
    if default_adb.is_file():
        return default_adb
    die("`adb` not found in PATH or ANDROID_HOME/platform-tools.", code=2)


def real_save_fingerprint(adb: Path) -> str:
    # Prefer SHA-256 via toybox sha256sum; fall back to ls -la if unavailable.
    r = run([str(adb), "shell", f"run-as {PKG} sha256sum files/* 2>/dev/null"])
    out = r.stdout.strip()
    if r.returncode == 0 and out:
        return out
    r2 = run([str(adb), "shell", f"run-as {PKG} ls -la files/"])
    return r2.stdout.strip()


def main() -> int:
    root = Path(__file__).resolve().parent.parent
    clang, sysroot = find_ndk_clang()
    adb = find_adb()

    # 1. Device connected?
    dev = run([str(adb), "devices"])
    online = [ln for ln in dev.stdout.splitlines()[1:] if ln.strip().endswith("\tdevice") or ln.strip().endswith(" device")]
    if not online:
        die("No Android device in 'device' state via adb. Connect the RP6 first.")

    # 2. Game must NOT be running (avoid any interference; never force-stop it ourselves).
    pid = run([str(adb), "shell", f"pidof {PKG}"])
    if pid.stdout.strip():
        die(f"Game process {PKG} is running (pid={pid.stdout.strip()}). Close it on the handheld first — refusing to force-stop.")

    print(f"[SELFTEST] Compiling ARM64 self-test (asserts forced ON via -UNDEBUG) with {clang.parent.parent.parent.parent.name} ...")
    with tempfile.TemporaryDirectory(prefix="gd_selftest_build_") as tmpdir:
        bin_local = Path(tmpdir) / "gd_selftest"
        cmd = [
            str(clang), "--target=aarch64-linux-android28", f"--sysroot={sysroot}",
            "-std=c++17", "-O1", "-UNDEBUG",
            "-Wall", "-Wextra", "-Wunused", "-Werror",
            "-static-libstdc++",
        ] + [str(root / s) for s in SELFTEST_SOURCES] + ["-o", str(bin_local), "-landroid", "-llog"]
        rc = run(cmd)
        if rc.returncode != 0 or not bin_local.is_file():
            print(rc.stdout)
            print(rc.stderr)
            die("Self-test C++ compilation/link failed (warnings-as-errors enabled).", code=1)

        before_fp = real_save_fingerprint(adb)
        print("[SELFTEST] Pushing standalone binary to /data/local/tmp (NOT installing APK) ...")
        push = run([str(adb), "push", str(bin_local), REMOTE_BIN])
        if push.returncode != 0:
            print(push.stderr)
            die("adb push failed.", code=2)

        try:
            ex = run([str(adb), "shell", f"chmod 755 {REMOTE_BIN} && cd /data/local/tmp && {REMOTE_BIN}"])
            print(ex.stdout.strip())
            if ex.stderr.strip():
                print(ex.stderr.strip(), file=sys.stderr)
            test_ok = (ex.returncode == 0 and "ALL 7 SUITES PASSED!" in ex.stdout)
        finally:
            run([str(adb), "shell", f"rm -f {REMOTE_BIN}"])
            run([str(adb), "shell", f"rm -rf {REMOTE_TEST_SAVES}"])

    after_fp = real_save_fingerprint(adb)
    saves_untouched = (before_fp == after_fp and bool(before_fp))
    print(f"[SELFTEST] Real game save files untouched: {saves_untouched}")
    if not test_ok:
        die("One or more of the 6 self-test suites FAILED on device (assertion abort or non-zero exit).", code=1)
    if not saves_untouched:
        die("Real game save fingerprint changed or unreadable during self-test!", code=1)

    print("[SELFTEST] PASS: ALL 7 SUITES PASSED on RP6 ARM64 (assertions active, -Werror clean, real saves untouched).")
    return 0


if __name__ == "__main__":
    sys.exit(main())
