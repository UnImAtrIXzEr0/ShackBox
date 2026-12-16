#!/usr/bin/env python3
"""Build our SHARC program (src/dsp) into the card's DSPPROG.BIN.

    python3 tools/sharc/build_dsp.py [--toolchain DIR] [--out DIR] [--runtime ours|toolchain]

The SHARC C compiler comes from github.com/va3bpf/sharc-toolchain. Unless
--toolchain or $SHARC_TOOLCHAIN names a built one, the script clones it at
a fixed commit into ~/.cache/open705/sharc-toolchain-REV and builds it
(`./build.sh --c-only`, about half a minute) the first time; every copy of
the repository on the machine then uses that one. That needs Linux (x86-64) with git, gcc
with 32-bit support, g++, make and python3; on Debian or Ubuntu:

    sudo apt install build-essential gcc-multilib git python3

It runs on Linux. build.py at the top of the repository runs it with the
rest of the build, and on Windows runs the whole build in WSL.

One program for every mode: the analog modes' receivers and modulators,
and the digital voice modes' front end (armlink.c; their protocols and
vocoders run on the ARM, src/modes). The memory map is src/dsp/ic705.ach.

Steps: every .c of src/dsp compiled (g21k's C89), linked into dsp.exe,
its symbols dumped (the toolchain's runtime/tools/coff21k.py), then the
program put behind the boot kernel (src/dsp/kernel.s) as the SHARC boots
it (tools/sharc/sharc_boot.py).

The C runtime (the start code before main, exit, and the compiler's
integer divide) is one of two, chosen by --runtime or $SHACKBOX_SHARC_RT:
  ours       src/dsp/rt (ShackBox's own, MIT; see src/dsp/rt/README.md):
             its crt0.s, start.c, exit.c and divsi3.c, linked by ld21k
             directly; nothing from the toolchain's runtime/ goes in
  toolchain  the toolchain's own (its runtime/src/crt0_21478.s, libc.a and
             the ctors table sharc-cc makes), as sharc-cc links by default
The default is RUNTIME below.

Out, in src/build/dsp unless --out says otherwise:
  DSPPROG.BIN  for the card's \\IC-705\\DSPPROG.BIN
  dsp.dump     the program's symbols (for tools/sharc/test_dsp_boot.py)
  obj/         the objects and dsp.exe
"""
import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
SRC = REPO / "src" / "dsp"

TOOLCHAIN_URL = "https://github.com/va3bpf/sharc-toolchain.git"
TOOLCHAIN_REV = "0e55aca69568d8dfb5d52cb4c954e60b5a975e47"   # main, as published
# built once per machine, shared by every copy of the repository
TOOLCHAIN_DIR = Path.home() / ".cache" / "open705" / f"sharc-toolchain-{TOOLCHAIN_REV[:12]}"

CFLAGS = ["-mADSP21478", "-O2"]
# the stack and heap, in words: as long as seg_stak and seg_heap in ic705.ach
STACK_WORDS, HEAP_WORDS = 0xF00, 0x10
LDFLAGS = [f"-mstack-size={STACK_WORDS:#x}", f"-mheap-size={HEAP_WORDS:#x}"]

RT = SRC / "rt"                 # our C runtime
RT_SOURCES = ["start.c", "exit.c", "divsi3.c"]
RUNTIMES = ("ours", "toolchain")
RUNTIME = "ours"                # the default; --runtime or $SHACKBOX_SHARC_RT choose


def run(cmd, cwd=None, stdout=None):
    print("+ " + " ".join(str(c) for c in cmd), flush=True)
    r = subprocess.run([str(c) for c in cmd], cwd=cwd, stdout=stdout)
    if r.returncode:
        sys.exit(f"build_dsp: failed ({r.returncode})")


def built(tc):
    return (tc / "sharc-cc").exists() and (tc / "runtime" / "lib" / "21478").is_dir()


def get_toolchain(arg):
    """A built toolchain: --toolchain DIR, $SHARC_TOOLCHAIN, or our own
    clone in ~/.cache/open705, made the first time."""
    arg = arg or os.environ.get("SHARC_TOOLCHAIN")
    if arg:
        tc = Path(arg).expanduser().resolve()
        if not built(tc):
            sys.exit(f"build_dsp: {tc} is not a built sharc-toolchain (./build.sh --c-only there)")
        return tc
    tc = TOOLCHAIN_DIR
    if not (tc / ".git").exists():
        tc.mkdir(parents=True, exist_ok=True)
        run(["git", "init", "-q"], tc)
        run(["git", "remote", "add", "origin", TOOLCHAIN_URL], tc)
    head = subprocess.run(["git", "rev-parse", "HEAD"], cwd=tc, capture_output=True, text=True).stdout.strip()
    if head != TOOLCHAIN_REV:
        run(["git", "fetch", "-q", "--depth", "1", "origin", TOOLCHAIN_REV], tc)
        run(["git", "-c", "advice.detachedHead=false", "checkout", "-q", "-f", TOOLCHAIN_REV], tc)
        (tc / ".built").unlink(missing_ok=True)
    if not (tc / ".built").exists():
        run(["sh", "build.sh", "--c-only"], tc)
        (tc / ".built").write_text(TOOLCHAIN_REV + "\n")
    return tc


def runtime_choice(arg=None):
    """--runtime, else $SHACKBOX_SHARC_RT, else RUNTIME."""
    rt = arg or os.environ.get("SHACKBOX_SHARC_RT") or RUNTIME
    if rt not in RUNTIMES:
        sys.exit(f"build_dsp: runtime {rt!r}: ours or toolchain")
    return rt


def link(tc, objs, exe, cwd, runtime, ach="ic705.ach"):
    """objs (object files in cwd, with ach) into exe, with the chosen C
    runtime. ours: our crt0 first, then the program, then our start, exit
    and divide, linked by ld21k itself, so that neither the toolchain's
    crt0 nor its ctors table nor its libc.a goes in (a call to anything else
    of its libc then fails to link)."""
    cc = tc / "sharc-cc"
    cwd = Path(cwd)
    if runtime == "toolchain":
        run(["sh", cc, *CFLAGS, "-a", ach, *LDFLAGS, *objs, "-o", exe], cwd)
        return
    shutil.copy2(RT / "rt.h", cwd / "rt.h")
    for f in ["crt0.s", *RT_SOURCES]:
        shutil.copy2(RT / f, cwd / f"rt_{f}")
    run(["sh", cc, *CFLAGS, "-c", *[f"rt_{f}" for f in RT_SOURCES]], cwd)
    run(["sh", cc, *CFLAGS, f"-DSTACK_WORDS={STACK_WORDS:#x}", f"-DHEAP_WORDS={HEAP_WORDS:#x}",
         "-c", "rt_crt0.s"], cwd)
    run([tc / "binutils" / "link" / "ld21k", "-a", ach, "-o", exe, "rt_crt0.o", *objs,
         *[f"rt_{Path(f).stem}.o" for f in RT_SOURCES]], cwd)


def build(tc, out, runtime=None):
    runtime = runtime_choice(runtime)
    print(f"build_dsp: C runtime: {runtime}", flush=True)
    cc = tc / "sharc-cc"
    obj = out / "obj"
    # the sources are compiled in obj/, as copies: sharc-cc writes its
    # objects into the current directory
    if obj.exists():
        shutil.rmtree(obj)
    obj.mkdir(parents=True)
    sources = sorted(SRC.glob("*.c"))
    for f in sources + sorted(SRC.glob("*.h")) + [SRC / "ic705.ach"]:
        shutil.copy2(f, obj)

    run(["sh", cc, *CFLAGS, "-c", *[f.name for f in sources]], obj)
    link(tc, [f.stem + ".o" for f in sources], "dsp.exe", obj, runtime)
    with open(out / "dsp.dump", "w") as dump:
        run([sys.executable, tc / "runtime" / "tools" / "coff21k.py", "dump", "dsp.exe"], obj, dump)
    run([sys.executable, REPO / "tools" / "sharc" / "sharc_boot.py",
         out / "DSPPROG.BIN", SRC / "kernel.s", out / "dsp.dump"], REPO)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--toolchain", help="a built sharc-toolchain to use instead of our own clone")
    ap.add_argument("--out", type=Path, default=REPO / "src" / "build" / "dsp",
                    help="where DSPPROG.BIN goes (default src/build/dsp)")
    ap.add_argument("--runtime", choices=RUNTIMES,
                    help=f"the C runtime (default: $SHACKBOX_SHARC_RT, else {RUNTIME})")
    args = ap.parse_args()
    args.out = args.out.resolve()
    if os.name == "nt":
        sys.exit("build_dsp: runs on Linux; on Windows use build.py, which builds in WSL")
    build(get_toolchain(args.toolchain), args.out, args.runtime)


if __name__ == "__main__":
    main()
