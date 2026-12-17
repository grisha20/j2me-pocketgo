#!/usr/bin/env python3
"""Cross-platform SDK auto-detection and optional installer (stdlib only).

Detects JDK, Zig / native C++ compiler, and MiyooCFW uClibc/musl toolchains
across Windows, Linux, and macOS (including GitHub Actions / Docker /opt/miyoo).

Usage:
  python3 tools/sdk.py --check
  python3 tools/sdk.py --zig          # download Zig 0.13.0 into .sdk/
  python3 tools/sdk.py --miyoo        # download MiyooCFW uClibc toolchain into .sdk/
"""

import argparse
import os
import platform
import shutil
import subprocess
import sys
import tarfile
import urllib.request
import zipfile
from pathlib import Path
from typing import Dict, List, Optional, Tuple

PROJ_DIR = Path(__file__).resolve().parent.parent
SDK_DIR = PROJ_DIR / ".sdk"

ZIG_VERSION = "0.13.0"
MIYOO_UCLIBC_URL = "https://github.com/NxHope/miyoo_dev/releases/download/v1.3.3/toolchain.7z"
USER_AGENT = "j2me-pocketgo-sdk/0.1"


def host_platform() -> Tuple[str, str]:
    sys_name = platform.system().lower()
    if sys_name.startswith("win"):
        os_key = "windows"
    elif sys_name == "darwin":
        os_key = "macos"
    else:
        os_key = "linux"

    m = platform.machine().lower()
    if m in ("amd64", "x86_64", "x64"):
        arch = "x86_64"
    elif m in ("arm64", "aarch64"):
        arch = "aarch64"
    else:
        arch = m
    return os_key, arch


def exe_name(base: str) -> str:
    return f"{base}.exe" if os.name == "nt" else base


def find_jdk() -> Dict[str, Optional[str]]:
    for env_key in ("J2ME_JAVA_HOME", "JAVA_HOME"):
        val = os.environ.get(env_key)
        if val:
            jbin = Path(val) / "bin"
            javac = jbin / exe_name("javac")
            jar = jbin / exe_name("jar")
            if javac.is_file() and jar.is_file():
                return {"javac": str(javac), "jar": str(jar), "source": env_key}
    javac = shutil.which("javac")
    jar = shutil.which("jar")
    if javac and jar:
        return {"javac": javac, "jar": jar, "source": "PATH"}
    return {"javac": None, "jar": None, "source": None}


def find_zig() -> Optional[Path]:
    env = os.environ.get("J2ME_ZIG")
    if env and Path(env).is_file():
        return Path(env)

    # Local .sdk/ and optional monorepo parent ../tools/zig-*
    search_roots = [SDK_DIR, PROJ_DIR.parent / "tools"]
    zig_bin = exe_name("zig")
    for root in search_roots:
        if not root.is_dir():
            continue
        for cand in sorted(root.glob("zig*"), reverse=True):
            p = cand / zig_bin
            if p.is_file():
                return p
            if cand.is_file() and cand.name == zig_bin:
                return cand

    w = shutil.which("zig")
    return Path(w) if w else None


def find_host_toolchain() -> Dict[str, object]:
    """Return host C/C++/AR command prefixes for the current OS."""
    os_key, arch = host_platform()
    zig = find_zig()
    if os_key == "windows":
        if zig:
            tgt = "aarch64-windows-gnu" if arch == "aarch64" else "x86_64-windows-gnu"
            return {
                "kind": "zig",
                "cc": [str(zig), "cc", "-target", tgt],
                "cxx": [str(zig), "c++", "-target", tgt],
                "ar": [str(zig), "ar"],
                "exe_suffix": ".exe",
                "is_clang": True,
            }
        gcc, gxx, ar = shutil.which("gcc"), shutil.which("g++"), shutil.which("ar")
        if gcc and gxx and ar:
            return {
                "kind": "gcc",
                "cc": [gcc],
                "cxx": [gxx],
                "ar": [ar],
                "exe_suffix": ".exe",
                "is_clang": False,
            }
        return {}

    # Linux / macOS: prefer native cc/c++ (zero download for CI & users), fall back to zig
    cc = os.environ.get("CC") or shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    ar = os.environ.get("AR") or shutil.which("ar")
    if cc and cxx and ar:
        is_clang = "clang" in Path(cc).name.lower() or os_key == "macos"
        return {
            "kind": "native",
            "cc": [cc],
            "cxx": [cxx],
            "ar": [ar],
            "exe_suffix": "",
            "is_clang": is_clang,
        }
    if zig:
        return {
            "kind": "zig",
            "cc": [str(zig), "cc"],
            "cxx": [str(zig), "c++"],
            "ar": [str(zig), "ar"],
            "exe_suffix": "",
            "is_clang": True,
        }
    return {}


def _detect_dynamic_linker(sysroot: Path, triple: str) -> str:
    env = os.environ.get("J2ME_DYNAMIC_LINKER")
    if env:
        return env
    lib_dir = sysroot / "lib"
    is_musl = "musl" in triple
    if is_musl:
        for name in ("ld-musl-arm.so.1", "ld-musl-armhf.so.1"):
            if (lib_dir / name).exists() or (lib_dir / name).is_symlink():
                return f"/lib/{name}"
        return "/lib/ld-musl-arm.so.1"

    # Prefer canonical unversioned uClibc loader over versioned ld-uClibc-1.0.x.so
    for name in ("ld-uClibc.so.0", "ld-uClibc.so.1"):
        if (lib_dir / name).exists() or (lib_dir / name).is_symlink():
            return f"/lib/{name}"
    if lib_dir.is_dir():
        for p in sorted(lib_dir.glob("ld-uClibc*.so*")):
            return f"/lib/{p.name}"
    return "/lib/ld-uClibc.so.0"


def _inspect_miyoo_root(root: Path) -> Optional[Dict[str, str]]:
    if not root.is_dir():
        return None
    bases = [root, root / "usr"]
    triples = [
        "arm-miyoo-linux-uclibcgnueabi",
        "arm-miyoo-linux-musleabi",
        "arm-buildroot-linux-uclibcgnueabi",
        "arm-buildroot-linux-musleabi",
    ]
    for base in bases:
        if not base.is_dir():
            continue
        for triple in triples:
            sysroot = base / triple / "sysroot"
            if not (sysroot / "usr" / "include").is_dir():
                continue
            crt_dir = None
            for cand in (sysroot / "usr" / "lib", sysroot / "lib"):
                if (cand / "crt1.o").is_file() and (cand / "crti.o").is_file():
                    crt_dir = cand
                    break
            if not crt_dir:
                continue

            gcc_root = base / "lib" / "gcc" / triple
            gcc_lib = None
            if gcc_root.is_dir():
                for ver in sorted(gcc_root.iterdir(), reverse=True):
                    if (ver / "crtbegin.o").is_file() and (ver / "libgcc.a").is_file():
                        gcc_lib = ver
                        break
            if not gcc_lib:
                continue

            linker = _detect_dynamic_linker(sysroot, triple)
            return {
                "root": str(root),
                "triple": triple,
                "sysroot": str(sysroot),
                "crt_dir": str(crt_dir),
                "gcc_lib": str(gcc_lib),
                "dynamic_linker": linker,
                "libc": "musl" if "musl" in triple else "uclibc",
            }
    return None


def find_miyoo_toolchain() -> Optional[Dict[str, str]]:
    candidates: List[Path] = []
    env = os.environ.get("J2ME_MIYOO_TOOLCHAIN")
    if env:
        candidates.append(Path(env))
    candidates.append(Path("/opt/miyoo"))
    if SDK_DIR.is_dir():
        for p in sorted(SDK_DIR.glob("miyoo*")):
            candidates.append(p)
        candidates.append(SDK_DIR / "toolchain")
    candidates.append(PROJ_DIR.parent / "toolchain" / "miyoo")

    for c in candidates:
        info = _inspect_miyoo_root(c)
        if info:
            return info
    return None


def _download(url: str, dst: Path) -> None:
    dst.parent.mkdir(parents=True, exist_ok=True)
    print(f"[sdk] downloading {url} -> {dst.name}...")
    req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    with urllib.request.urlopen(req, timeout=120) as r, open(dst, "wb") as f:
        shutil.copyfileobj(r, f)


def install_zig() -> Path:
    existing = find_zig()
    if existing:
        print(f"[sdk] zig already present: {existing}")
        return existing

    os_key, arch = host_platform()
    ext = "zip" if os_key == "windows" else "tar.xz"
    folder = f"zig-{os_key}-{arch}-{ZIG_VERSION}"
    url = f"https://ziglang.org/download/{ZIG_VERSION}/{folder}.{ext}"
    archive = SDK_DIR / f"{folder}.{ext}"
    _download(url, archive)

    print(f"[sdk] extracting {archive.name}...")
    if ext == "zip":
        with zipfile.ZipFile(archive) as zf:
            zf.extractall(SDK_DIR)
    else:
        with tarfile.open(archive, "r:xz") as tf:
            tf.extractall(SDK_DIR)
    archive.unlink(missing_ok=True)

    zig = find_zig()
    if not zig:
        raise RuntimeError(f"zig binary not found after extracting {folder}")
    print(f"[sdk] installed zig: {zig}")
    return zig


def install_miyoo_uclibc() -> Dict[str, str]:
    existing = find_miyoo_toolchain()
    if existing:
        print(f"[sdk] miyoo toolchain already present: {existing['root']} ({existing['triple']})")
        return existing

    sevenz = shutil.which("7z") or shutil.which("7zz") or shutil.which("7zr")
    if not sevenz:
        raise RuntimeError("7z not found on PATH (install p7zip-full on Linux or 7-Zip on Windows)")

    dst = SDK_DIR / "miyoo-uclibc"
    archive = SDK_DIR / "miyoo-toolchain.7z"
    _download(MIYOO_UCLIBC_URL, archive)
    dst.mkdir(parents=True, exist_ok=True)
    print(f"[sdk] extracting {archive.name} -> {dst}...")
    res = subprocess.run([sevenz, "x", "-y", f"-o{dst}", str(archive)], capture_output=True, text=True)
    if res.returncode not in (0, 2):
        raise RuntimeError(f"7z failed ({res.returncode}): {res.stderr[:400]}")
    archive.unlink(missing_ok=True)

    # Locate extracted root (archive may contain top-level toolchain/ dir)
    for cand in (dst, dst / "toolchain", dst / "miyoo"):
        info = _inspect_miyoo_root(cand)
        if info:
            print(f"[sdk] installed miyoo toolchain: {info['root']} ({info['triple']})")
            return info
    raise RuntimeError(f"Miyoo sysroot not found under {dst}")


def print_doctor() -> int:
    os_key, arch = host_platform()
    jdk = find_jdk()
    zig = find_zig()
    host = find_host_toolchain()
    miyoo = find_miyoo_toolchain()

    print(f"Platform : {os_key}/{arch}")
    print(f"JDK      : {jdk['javac'] or 'MISSING'} ({jdk['source'] or '-'})")
    print(f"Host CC  : {host.get('cc') if host else 'MISSING'} ({host.get('kind', '-')})")
    print(f"Zig      : {zig or 'not found (required for --target miyoo)'}")
    if miyoo:
        print(f"Miyoo    : {miyoo['root']}")
        print(f"  triple : {miyoo['triple']} ({miyoo['libc']})")
        print(f"  linker : {miyoo['dynamic_linker']}")
    else:
        print("Miyoo    : not found (set J2ME_MIYOO_TOOLCHAIN or install to /opt/miyoo)")
    return 0 if (jdk["javac"] and host) else 1


def main() -> int:
    p = argparse.ArgumentParser(description="j2me-pocketgo SDK helper")
    p.add_argument("--check", action="store_true", help="print detected toolchains")
    p.add_argument("--zig", action="store_true", help="download Zig 0.13.0 into .sdk/")
    p.add_argument("--miyoo", action="store_true", help="download MiyooCFW uClibc toolchain into .sdk/")
    args = p.parse_args()

    if args.zig:
        install_zig()
    if args.miyoo:
        install_miyoo_uclibc()
    return print_doctor()


if __name__ == "__main__":
    raise SystemExit(main())
