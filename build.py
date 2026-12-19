#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
j2me-pocketgo build system (cross-platform: Windows / Linux / macOS).

Usage:
  py build.py doctor                      # inspect detected JDK, Host CC, Zig, Miyoo SDK
  py build.py classlib                    # build build/classlib.jar
  py build.py host                        # build build/host/j2me_host[.exe]
  py build.py miyoo                       # build build/miyoo/j2me_pocketgo.elf
  py build.py test                        # build classlib + host and run all 8 tests
  py build.py release [--suffix TAG]      # stage MiyooCFW SD package + .zip
  py build.py all                         # classlib + host + miyoo
"""

import argparse
import os
import shutil
import subprocess
import sys
import zipfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

PROJ_DIR = Path(__file__).resolve().parent
BUILD_DIR = PROJ_DIR / "build"
sys.path.insert(0, str(PROJ_DIR / "tools"))

import sdk  # noqa: E402

CORE_DIRS = ["vm", "util", "midp", "audio", "ui", "m3g"]
M3G_DIR = PROJ_DIR / "src" / "m3g"
AMR_DIR = PROJ_DIR / "src" / "third_party" / "opencore-amr"
COMMON_DIR = PROJ_DIR / "src" / "platform" / "common"
HOST_DIR = PROJ_DIR / "src" / "platform" / "host"
MIYOO_DIR = PROJ_DIR / "src" / "platform" / "miyoo"


def run_cmd(cmd, cwd=None, check=True):
    res = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)
    if check and res.returncode != 0:
        print(f"[ERR] Command failed ({res.returncode}): {' '.join(map(str, cmd))}")
        if res.stdout:
            print(res.stdout)
        if res.stderr:
            print(res.stderr)
        sys.exit(res.returncode)
    return res


def newest_mtime(paths):
    t = 0.0
    for p in paths:
        if p.exists():
            mt = p.stat().st_mtime
            if mt > t:
                t = mt
    return t


def build_classlib() -> Path:
    jdk = sdk.find_jdk()
    if not jdk["javac"]:
        print("[ERR] JDK (javac/jar) not found. Install JDK 8+ or set JAVA_HOME.")
        sys.exit(1)

    src_root = PROJ_DIR / "classlib" / "src"
    out_jar = BUILD_DIR / "classlib.jar"
    cls_dir = BUILD_DIR / "classlib_classes"

    java_files = sorted(src_root.rglob("*.java"))
    if not java_files:
        print(f"[ERR] No Java files in {src_root}")
        sys.exit(1)

    if out_jar.exists() and out_jar.stat().st_mtime >= newest_mtime(java_files):
        print(f"[classlib] up-to-date: {out_jar}")
        return out_jar

    if cls_dir.exists():
        shutil.rmtree(cls_dir)
    cls_dir.mkdir(parents=True, exist_ok=True)

    print(f"[classlib] compiling {len(java_files)} Java files (javac --release 8)...")
    args_file = BUILD_DIR / "classlib_sources.txt"
    args_file.write_text("\n".join(str(f) for f in java_files) + "\n", encoding="utf-8")

    run_cmd([
        jdk["javac"],
        "--release", "8",
        "-g:none",
        "-nowarn",
        "-encoding", "UTF-8",
        "-d", str(cls_dir),
        f"@{args_file}",
    ])

    out_jar.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(out_jar, "w", compression=zipfile.ZIP_STORED) as zf:
        for f in sorted(cls_dir.rglob("*.class")):
            zf.write(f, f.relative_to(cls_dir).as_posix())

    print(f"[classlib] built {out_jar} ({out_jar.stat().st_size / 1024:.1f} KB)")
    return out_jar


def collect_c_sources(extra_dirs):
    srcs = []
    for d in CORE_DIRS:
        srcs.extend(sorted((PROJ_DIR / "src" / d).glob("*.c")))
    for ed in extra_dirs:
        srcs.extend(sorted(ed.glob("*.c")))
    return srcs


def newest_header_mtime():
    return newest_mtime((PROJ_DIR / "src").rglob("*.h"))


def needs_rebuild(src: Path, obj: Path, hdr_mtime: float) -> bool:
    if not obj.exists():
        return True
    ot = obj.stat().st_mtime
    return src.stat().st_mtime > ot or hdr_mtime > ot


def compile_batch(jobs):
    if not jobs:
        return
    workers = min(os.cpu_count() or 4, 8)

    def _one(job):
        src, obj, cmd = job
        obj.parent.mkdir(parents=True, exist_ok=True)
        res = subprocess.run(cmd, capture_output=True, text=True)
        return src, res

    with ThreadPoolExecutor(max_workers=workers) as ex:
        for src, res in ex.map(_one, jobs):
            if res.returncode != 0:
                print(f"[ERR] Failed compiling {src}:")
                if res.stdout:
                    print(res.stdout)
                if res.stderr:
                    print(res.stderr)
                sys.exit(res.returncode)
            if res.stderr.strip():
                print(res.stderr.strip())


def build_amr_lib(target: str, host_tc=None, zig_exe: Path = None, miyoo_tc=None) -> Path:
    obj_root = BUILD_DIR / target / "obj_amr"
    lib_out = BUILD_DIR / target / "libamrnb.a"
    cpp_files = sorted(AMR_DIR.rglob("*.cpp"))
    if not cpp_files:
        print(f"[ERR] OpenCORE AMR-NB sources missing in {AMR_DIR}")
        sys.exit(1)

    hdr_t = max((h.stat().st_mtime for h in AMR_DIR.rglob("*.h")), default=0.0)
    if lib_out.exists():
        lt = lib_out.stat().st_mtime
        if lt >= hdr_t and all(f.stat().st_mtime <= lt for f in cpp_files):
            return lib_out

    gsm = AMR_DIR / "opencore" / "codecs_v2" / "audio" / "gsm_amr"
    incs = [
        AMR_DIR / "amrnb",
        AMR_DIR / "oscl",
        gsm / "amr_nb" / "dec" / "src",
        gsm / "amr_nb" / "common" / "include",
        gsm / "amr_nb" / "dec" / "include",
        gsm / "common" / "dec" / "include",
        gsm / "amr_nb" / "common" / "src",
    ]

    if target == "miyoo":
        cxxflags = [
            str(zig_exe), "c++",
            "-target", "arm-linux-musleabi",
            "-mcpu=arm926ej_s", "-marm", "-mfloat-abi=soft",
            "-DPV_CPU_ARCH_VERSION=5", "-DPV_COMPILER=1",
            "-std=c++11", "-O2", "-fomit-frame-pointer",
            "-fno-exceptions", "-fno-rtti", "-fno-common", "-fno-PIC",
            "-ffunction-sections", "-fdata-sections", "-w",
        ]
        for inc in incs:
            cxxflags.extend(["-I", str(inc)])
        cxxflags.extend(["-I", str(Path(miyoo_tc["sysroot"]) / "usr" / "include")])
        ar_cmd = [str(zig_exe), "ar"]
    else:
        cxxflags = list(host_tc["cxx"]) + [
            "-std=c++11", "-O2", "-fno-exceptions", "-fno-rtti", "-w",
        ]
        for inc in incs:
            cxxflags.extend(["-I", str(inc)])
        ar_cmd = list(host_tc["ar"])

    objs = []
    jobs = []
    for s in cpp_files:
        rel = s.relative_to(AMR_DIR)
        obj = obj_root / rel.with_suffix(".o")
        objs.append(obj)
        if needs_rebuild(s, obj, hdr_t):
            jobs.append((s, obj, cxxflags + ["-c", str(s), "-o", str(obj)]))

    print(f"[{target}] compiling {len(jobs)}/{len(cpp_files)} OpenCORE AMR-NB files...")
    compile_batch(jobs)
    lib_out.parent.mkdir(parents=True, exist_ok=True)
    if lib_out.exists():
        lib_out.unlink()
    run_cmd(ar_cmd + ["rcs", str(lib_out)] + [str(o) for o in objs])
    print(f"[{target}] archived {lib_out.name} ({lib_out.stat().st_size / 1024:.1f} KB)")
    return lib_out


def build_host() -> Path:
    host_tc = sdk.find_host_toolchain()
    if not host_tc:
        print("[ERR] No host C/C++ compiler found (install gcc/clang or run `py tools/sdk.py --zig`).")
        sys.exit(1)

    amr_lib = build_amr_lib("host", host_tc=host_tc)
    srcs = collect_c_sources([COMMON_DIR, HOST_DIR])
    cpp_srcs = sorted(M3G_DIR.glob("*.cpp"))
    obj_root = BUILD_DIR / "host" / "obj"
    out_exe = BUILD_DIR / "host" / f"j2me_host{host_tc['exe_suffix']}"
    hdr_t = newest_header_mtime()

    posix_defs = ["-D_GNU_SOURCE=1"] if sdk.host_platform()[0] != "windows" else []
    cflags = list(host_tc["cc"]) + [
        "-std=c99", "-O2",
        "-Wall", "-Wextra", "-Wno-unused-parameter",
        "-Wno-missing-field-initializers",
    ] + posix_defs
    cxxflags = list(host_tc["cxx"]) + [
        "-std=c++17", "-O2", "-fno-exceptions", "-fno-rtti",
        "-Wall", "-Wno-unused-parameter",
    ] + posix_defs

    objs = []
    jobs = []
    for s in srcs:
        rel = s.relative_to(PROJ_DIR / "src")
        obj = obj_root / rel.with_suffix(".o")
        objs.append(obj)
        if needs_rebuild(s, obj, hdr_t):
            jobs.append((s, obj, cflags + ["-c", str(s), "-o", str(obj)]))
    for s in cpp_srcs:
        rel = s.relative_to(PROJ_DIR / "src")
        obj = obj_root / rel.with_suffix(".o")
        objs.append(obj)
        if needs_rebuild(s, obj, hdr_t):
            jobs.append((s, obj, cxxflags + ["-c", str(s), "-o", str(obj)]))

    print(f"[host] compiling {len(jobs)}/{len(srcs) + len(cpp_srcs)} C/C++ files ({host_tc['kind']})...")
    compile_batch(jobs)

    out_exe.parent.mkdir(parents=True, exist_ok=True)
    link_cmd = list(host_tc["cc"]) + ["-O2", "-o", str(out_exe)] + [str(o) for o in objs] + [str(amr_lib), "-lm"]
    print(f"[host] linking {out_exe.name}...")
    run_cmd(link_cmd)
    print(f"[host] built {out_exe} ({out_exe.stat().st_size / 1024:.1f} KB)")
    return out_exe


def build_miyoo() -> Path:
    zig_exe = sdk.find_zig()
    if not zig_exe:
        print("[ERR] Zig 0.13.0 not found. Run `py tools/sdk.py --zig` or set J2ME_ZIG.")
        sys.exit(1)
    miyoo_tc = sdk.find_miyoo_toolchain()
    if not miyoo_tc:
        print("[ERR] MiyooCFW sysroot not found. Install to /opt/miyoo, set J2ME_MIYOO_TOOLCHAIN, or run `py tools/sdk.py --miyoo`.")
        sys.exit(1)

    sysroot = Path(miyoo_tc["sysroot"])
    crt_dir = Path(miyoo_tc["crt_dir"])
    gcc_lib = Path(miyoo_tc["gcc_lib"])
    dyn_linker = miyoo_tc["dynamic_linker"]

    amr_lib = build_amr_lib("miyoo", zig_exe=zig_exe, miyoo_tc=miyoo_tc)
    srcs = collect_c_sources([COMMON_DIR, MIYOO_DIR])
    cpp_srcs = sorted(M3G_DIR.glob("*.cpp"))
    obj_root = BUILD_DIR / "miyoo" / "obj"
    out_elf = BUILD_DIR / "miyoo" / "j2me_pocketgo.elf"
    hdr_t = newest_header_mtime()

    # No -flto (causes I/O error with zig 0.13 + Miyoo uClibc). Strictly -marm!
    common_arm = [
        "-target", "arm-linux-musleabi",
        "-mcpu=arm926ej_s",
        "-marm",
        "-mfloat-abi=soft",
        "-O3",
        "-fomit-frame-pointer",
        "-fno-common",
        "-fno-PIC",
        "-ffunction-sections",
        "-fdata-sections",
        "-D_GNU_SOURCE=1",
        "-D_REENTRANT",
        "-Wno-bitwise-op-parentheses",
        "-Wno-shift-op-parentheses",
        "-I", str(PROJ_DIR / "src"),
        "-I", str(sysroot / "usr" / "include"),
        "-I", str(sysroot / "usr" / "include" / "SDL"),
    ]
    cflags = [str(zig_exe), "cc", "-std=c99", "-Wall", "-Wextra",
              "-Wno-unused-parameter", "-Wno-missing-field-initializers"] + common_arm
    cxxflags = [str(zig_exe), "c++", "-std=c++17", "-fno-exceptions", "-fno-rtti",
                "-Wall", "-Wno-unused-parameter"] + common_arm

    objs = []
    jobs = []
    for s in srcs:
        rel = s.relative_to(PROJ_DIR / "src")
        obj = obj_root / rel.with_suffix(".o")
        objs.append(obj)
        if needs_rebuild(s, obj, hdr_t):
            jobs.append((s, obj, cflags + ["-c", str(s), "-o", str(obj)]))
    for s in cpp_srcs:
        rel = s.relative_to(PROJ_DIR / "src")
        obj = obj_root / rel.with_suffix(".o")
        objs.append(obj)
        if needs_rebuild(s, obj, hdr_t):
            jobs.append((s, obj, cxxflags + ["-c", str(s), "-o", str(obj)]))

    print(f"[miyoo] compiling {len(jobs)}/{len(srcs) + len(cpp_srcs)} C/C++ files ({miyoo_tc['triple']}, {miyoo_tc['libc']})...")
    compile_batch(jobs)

    out_elf.parent.mkdir(parents=True, exist_ok=True)
    sysroot_s = sysroot.as_posix()
    crt_s = crt_dir.as_posix()
    gcc_lib_s = gcc_lib.as_posix()

    link_cmd = [
        str(zig_exe), "ld.lld",
        f"--sysroot={sysroot_s}",
        "-m", "armelf_linux_eabi",
        "-O3",
        "--gc-sections",
        f"{crt_s}/crt1.o",
        f"{crt_s}/crti.o",
        f"{gcc_lib_s}/crtbegin.o",
    ] + [o.as_posix() for o in objs] + [
        amr_lib.as_posix(),
        "-L", f"{sysroot_s}/usr/lib",
        "-L", f"{sysroot_s}/lib",
        "-L", gcc_lib_s,
        "-lSDL",
        "-lpthread",
        "-lm",
        "-lc",
        "-lgcc",
        f"{gcc_lib_s}/crtend.o",
        f"{crt_s}/crtn.o",
        "-dynamic-linker", dyn_linker,
        "-s",
        "-o", out_elf.as_posix(),
    ]
    print(f"[miyoo] linking {out_elf.name} (PT_INTERP={dyn_linker})...")
    run_cmd(link_cmd)
    print(f"[miyoo] built {out_elf} ({out_elf.stat().st_size / 1024:.1f} KB)")
    return out_elf


def run_tests():
    jdk = sdk.find_jdk()
    classlib = build_classlib()
    host_exe = build_host()

    test_out = BUILD_DIR / "tests"
    if test_out.exists():
        shutil.rmtree(test_out)
    java_cls = test_out / "classes"
    java_cls.mkdir(parents=True, exist_ok=True)

    # 1. Core Java CLDC & JSR-75 tests
    test_java_files = sorted((PROJ_DIR / "tests" / "java").glob("*.java"))
    print(f"[test] compiling {len(test_java_files)} CLDC/JSR-75 Java tests...")
    run_cmd([
        jdk["javac"], "--release", "8", "-nowarn", "-encoding", "UTF-8",
        "-cp", str(classlib), "-d", str(java_cls),
    ] + [str(f) for f in test_java_files])

    passed = 0
    failed = 0

    for exp in sorted((PROJ_DIR / "tests" / "java").glob("*.expected")):
        name = exp.stem
        data_dir = test_out / f"data-{name}"
        res = subprocess.run(
            [str(host_exe), "--classlib", str(classlib), "--data", str(data_dir),
             "-cp", str(java_cls), "-main", name],
            capture_output=True, text=True, timeout=60
        )
        got = res.stdout.replace("\r\n", "\n")
        want = exp.read_text(encoding="utf-8").replace("\r\n", "\n")
        if res.returncode == 0 and got == want:
            passed += 1
            print(f"  PASS {name}")
        else:
            failed += 1
            print(f"  FAIL {name} (rc={res.returncode})")
            if res.stderr:
                print(res.stderr[:400])
            print(f"    expected len={len(want)}, got len={len(got)}")
            for idx, (a, b) in enumerate(zip(want.splitlines(), got.splitlines()), 1):
                if a != b:
                    print(f"    line {idx}:\n      want: {a!r}\n      got : {b!r}")
                    break

    # 2. MIDlet tests
    midlets_dir = PROJ_DIR / "tests" / "midlets"
    midlet_jars = test_out / "midlets"
    midlet_jars.mkdir(parents=True, exist_ok=True)
    for mdir in sorted(p for p in midlets_dir.iterdir() if p.is_dir()):
        mname = mdir.name
        mcls = midlet_jars / mname
        mcls.mkdir(parents=True, exist_ok=True)
        msrcs = sorted((mdir / "src").rglob("*.java"))
        run_cmd([
            jdk["javac"], "--release", "8", "-nowarn", "-encoding", "UTF-8",
            "-cp", str(classlib), "-d", str(mcls),
        ] + [str(f) for f in msrcs])
        res_dir = mdir / "res"
        if res_dir.is_dir():
            for rf in res_dir.rglob("*"):
                if rf.is_file():
                    dst = mcls / rf.relative_to(res_dir)
                    dst.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copy2(rf, dst)
        mjar = midlet_jars / f"{mname}.jar"
        run_cmd([jdk["jar"], "cfm", str(mjar), str(mdir / "MANIFEST.MF"), "-C", str(mcls), "."])

        exp_txt = mdir / "expected.txt"
        if not exp_txt.exists():
            continue
        rms_dir = test_out / f"rms-{mname}"
        shot_ppm = test_out / f"midlet-{mname}.ppm"
        res = subprocess.run(
            [str(host_exe), "--classlib", str(classlib), "--data", str(rms_dir),
             "--run-ms", "4000", "--screenshot", str(shot_ppm), str(mjar)],
            capture_output=True, text=True, timeout=60
        )
        got = res.stdout.replace("\r\n", "\n")
        want = exp_txt.read_text(encoding="utf-8").replace("\r\n", "\n")
        if res.returncode == 0 and got == want:
            passed += 1
            print(f"  PASS midlet {mname}")
        else:
            failed += 1
            print(f"  FAIL midlet {mname} (rc={res.returncode})")
            if res.stderr:
                print(res.stderr[:400])
            for idx, (a, b) in enumerate(zip(want.splitlines(), got.splitlines()), 1):
                if a != b:
                    print(f"    line {idx}:\n      want: {a!r}\n      got : {b!r}")
                    break

    print(f"[test] {passed} passed, {failed} failed")
    if failed > 0:
        sys.exit(1)


def build_release(suffix: str = "") -> Path:
    classlib = build_classlib()
    elf = build_miyoo()
    icon = PROJ_DIR / "assets" / "j2me-pocketgo.png"
    if not icon.exists():
        run_cmd([sys.executable, str(PROJ_DIR / "tools" / "make_icon.py")])

    tag = f"-{suffix}" if suffix else ""
    rel_root = PROJ_DIR / "release"
    stage = rel_root / f"j2me-pocketgo-miyoo{tag}"
    if stage.exists():
        shutil.rmtree(stage)

    emu_dir = stage / "emus" / "j2me-pocketgo"
    gmenu_dir = stage / "gmenu2x" / "sections" / "emulators"
    roms_dir = stage / "roms" / "JAVA"
    for d in (emu_dir, gmenu_dir, roms_dir):
        d.mkdir(parents=True, exist_ok=True)

    shutil.copy2(elf, emu_dir / "j2me_pocketgo.elf")
    shutil.copy2(classlib, emu_dir / "classlib.jar")
    shutil.copy2(icon, emu_dir / "j2me-pocketgo.png")
    for lic_name in ("LICENSE", "LICENSE.Nano-Java"):
        lic = PROJ_DIR / lic_name
        if lic.exists():
            shutil.copy2(lic, emu_dir / lic_name)

    shortcut = (
        "title=J2ME PocketGo\n"
        "description=Standalone J2ME / 3D M3G Emulator\n"
        "icon=/mnt/emus/j2me-pocketgo/j2me-pocketgo.png\n"
        "exec=/mnt/emus/j2me-pocketgo/j2me_pocketgo.elf\n"
        "params=--roms /mnt/roms/JAVA\n"
        "clock=702\n"
    )
    (gmenu_dir / "j2me-pocketgo").write_bytes(shortcut.encode("utf-8"))

    roms_readme = (
        "Copy your .jar / .jad J2ME games into /mnt/roms/JAVA (/mnt/roms/J2ME also works as fallback).\n"
        "Положите ваши J2ME-игры (.jar / .jad) в /mnt/roms/JAVA (/mnt/roms/J2ME тоже поддерживается).\n"
        "\n"
        "If copying files manually instead of unzipping directly on the device, run:\n"
        "  chmod +x /mnt/emus/j2me-pocketgo/j2me_pocketgo.elf\n"
        "\n"
        "In-game hotkeys:\n"
        "  START+SELECT / RESET : Pause menu (scale, ROT90, presets, remap, save .ini)\n"
        "  SELECT + B           : Virtual 0-9 * # numpad\n"
        "  SELECT + A           : Debug HUD (FPS / present / heap)\n"
        "  SELECT + X           : Cycle scale / ROT90 CCW\n"
        "  SELECT + Y           : Toggle mute\n"
    )
    (roms_dir / "README.txt").write_bytes(roms_readme.encode("utf-8"))

    zip_path = rel_root / f"j2me-pocketgo-miyoo{tag}.zip"
    if zip_path.exists():
        zip_path.unlink()
    with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
        for p in sorted(stage.rglob("*")):
            if not p.is_file():
                continue
            arc = p.relative_to(stage).as_posix()
            zi = zipfile.ZipInfo(arc)
            zi.compress_type = zipfile.ZIP_DEFLATED
            mode = 0o755 if p.name.endswith(".elf") else 0o644
            zi.external_attr = (0o100000 | mode) << 16
            zf.writestr(zi, p.read_bytes())

    print(f"[release] staged {stage}")
    print(f"[release] built  {zip_path} ({zip_path.stat().st_size / 1024:.1f} KB)")
    return zip_path


def main():
    p = argparse.ArgumentParser(description="j2me-pocketgo build tool")
    p.add_argument("target", nargs="?", default="all",
                   choices=["doctor", "classlib", "host", "miyoo", "test", "release", "all"])
    p.add_argument("--suffix", default="", help="optional suffix for release zip (e.g. uclibc, musl)")
    args = p.parse_args()

    if args.target == "doctor":
        raise SystemExit(sdk.print_doctor())
    elif args.target == "classlib":
        build_classlib()
    elif args.target == "host":
        build_host()
    elif args.target == "miyoo":
        build_miyoo()
    elif args.target == "test":
        run_tests()
    elif args.target == "release":
        build_release(args.suffix)
    elif args.target == "all":
        build_classlib()
        build_host()
        build_miyoo()


if __name__ == "__main__":
    main()
