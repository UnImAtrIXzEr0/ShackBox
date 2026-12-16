#!/usr/bin/env python3
"""Run the SHARC C runtime (src/dsp/rt) in the upstream SHARC simulator.

    python3 tools/sharc/test_rt_sim.py [--runtime ours|toolchain] [--random N]
    python3 tools/sharc/test_rt_sim.py --dsp A.dump [B.dump]

Without --dsp: tools/sharc/rt_prog.c is compiled and linked with the
chosen runtime (build_dsp.link; default ours), loaded straight into the
simulator's memory (no boot kernel: that is test_dsp_boot.py's job) and
run from ___sharc_entry until it idles. Checked:
- at main's first instruction, what the C Tools Manual says the compiler
  relies on: M5 = M13 = 0, M6 = M14 = 1, M7 = M15 = -1, every L register 0,
  I6 and I7 inside the stack, and MODE1 with RND32 set and TRUNC, ALUSAT,
  SSE, PEYEN, CBUFEN, BR0, BR8 and the secondary register bits clear;
- the compiled / and % on the operand pairs written into in_a, in_b (edge
  cases and N random pairs, 1500 by default) against Python's model of
  C's rules plus our documented choices for divide by zero;
- exit: the atexit handlers ran last first, __sharc_exit_status is 7
  (main's return value), and the program ends in IDLE.
With --runtime toolchain the same program is linked with the toolchain's
runtime: an A/B that reports where its results differ from ours (only
cases C leaves undefined may differ) and how its start state compares.

With --dsp: the DSP program's dump(s) (build_dsp.py's dsp.dump) run from
___sharc_entry with no peripherals for a fixed number of steps; prints the
state at main and the peripheral (IOP) writes, and with two dumps, whether
both make the same IOP writes in the same order.

Exit status 0 when every check passed.
"""
import argparse
import random
import shutil
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import build_dsp                # noqa: E402
import sharc_boot as B          # noqa: E402
import test_dsp_boot as T       # noqa: E402  (the simulator, fetched the first time)

S = T.S
M32 = 0xFFFFFFFF
INT_MIN, INT_MAX = -0x80000000, 0x7FFFFFFF

# MODE1 bits (SHARC Processor Programming Reference rev 2.4, Table A-1)
RND32 = 1 << 16
MUST_CLEAR = {"BR8": 0, "BR0": 1, "SRCU": 2, "SRD1H": 3, "SRD1L": 4, "SRD2H": 5,
              "SRD2L": 6, "SRRFH": 7, "SRRFL": 10, "ALUSAT": 13, "SSE": 14,
              "TRUNC": 15, "PEYEN": 21, "BDCST1": 22, "BDCST9": 23, "CBUFEN": 24}

checks = failed = 0


def check(ok, what):
    global checks, failed
    checks += 1
    if not ok:
        failed += 1
        print(f"FAIL {what}")


def s32(v):
    v &= M32
    return v - (1 << 32) if v >> 31 else v


def model(a, b):
    """C's / and % on int and unsigned int (truncation toward zero), with
    our runtime's choices where C has none (src/dsp/rt/divsi3.c)."""
    if b == 0:
        q, r = -1, a
    else:
        q = abs(a) // abs(b)
        if (a < 0) != (b < 0):
            q = -q
        r = a - q * b
    ua, ub = a & M32, b & M32
    uq, ur = (M32, ua) if ub == 0 else (ua // ub, ua % ub)
    return s32(q), s32(r), uq, ur


def operands(n_random, seed=705):
    edge = [INT_MIN, INT_MIN + 1, -0x40000000, -65536, -256, -7, -3, -2, -1, 0, 1, 2, 3,
            7, 255, 256, 65535, 0x40000000, INT_MAX - 1, INT_MAX]
    pairs = [(a, b) for a in edge for b in edge if b != 0]
    pairs += [(a, 0) for a in (INT_MIN, -5, 0, 5, INT_MAX)]
    rng = random.Random(seed)
    for _ in range(n_random):
        # operands of every size: a random length of bits, then the sign
        a = rng.getrandbits(rng.randint(1, 32))
        b = rng.getrandbits(rng.randint(1, 32)) or 1
        pairs.append((s32(a), s32(b)))
    return pairs


def compile_prog(runtime, work):
    tc = build_dsp.get_toolchain(None)
    shutil.copy2(HERE / "rt_prog.c", work / "rt_prog.c")
    shutil.copy2(build_dsp.SRC / "ic705.ach", work / "ic705.ach")
    build_dsp.run(["sh", tc / "sharc-cc", *build_dsp.CFLAGS, "-c", "rt_prog.c"], work)
    build_dsp.link(tc, ["rt_prog.o"], "rt_prog.exe", work, runtime)
    dump = work / "rt_prog.dump"
    with open(dump, "w") as f:
        build_dsp.run([sys.executable, tc / "runtime" / "tools" / "coff21k.py", "dump",
                       "rt_prog.exe"], work, f)
    return dump


def load(dump):
    records, syms = B.read_dump(dump)
    sim = T.Sharc()
    for a, kind, v, _ in records:
        if kind == "i":
            sim.wr48(a, v)
        else:
            sim.wr(a, v)
    sim.goto(syms["___sharc_entry"])
    return sim, syms


def state(sim):
    return {"M": [s32(m) for m in sim.M], "L": list(sim.Lr), "I6": sim.I[6], "I7": sim.I[7],
            "MODE1": sim.sreg["MODE1"]}


def check_start(st, syms, label):
    m = st["M"]
    check((m[5], m[6], m[7], m[13], m[14], m[15]) == (0, 1, -1, 0, 1, -1),
          f"{label}: M5 M6 M7 M13 M14 M15 = {m[5]} {m[6]} {m[7]} {m[13]} {m[14]} {m[15]}")
    check(not any(st["L"]), f"{label}: L registers {st['L']}")
    lo, hi = syms["___sharc_stack"], syms["___sharc_stack"] + build_dsp.STACK_WORDS
    check(lo <= st["I7"] < hi and lo <= st["I6"] < hi,
          f"{label}: I6 {st['I6']:#x} I7 {st['I7']:#x} outside the stack {lo:#x}..{hi - 1:#x}")
    mode1 = st["MODE1"]
    check(mode1 & RND32, f"{label}: MODE1 {mode1:#x}: RND32 clear")
    bad = [n for n, b in MUST_CLEAR.items() if mode1 >> b & 1]
    check(not bad, f"{label}: MODE1 {mode1:#x}: {bad} set")


def run_until(sim, stop_pc=None, steps=200_000_000):
    """Steps until stop_pc is reached (True) or the simulator halts (its
    reason)."""
    try:
        for _ in range(steps):
            if sim.pc == stop_pc:
                return True
            sim.step()
    except S.Halt as e:
        return str(e)
    return "step limit"


def test_prog(runtime, n_random):
    with tempfile.TemporaryDirectory() as d:
        dump = compile_prog(runtime, Path(d))
        sim, syms = load(dump)
    pairs = operands(n_random)
    if len(pairs) > 2048:
        sys.exit("too many pairs for rt_prog.c's MAX_TESTS")
    for k, (a, b) in enumerate(pairs):
        sim.wr(syms["_in_a"] + k, a & M32)
        sim.wr(syms["_in_b"] + k, b & M32)
    sim.wr(syms["_n_tests"], len(pairs))

    got_main = run_until(sim, syms["_main"])
    check(got_main is True, f"{runtime}: main reached ({got_main})")
    st = state(sim)
    print(f"{runtime}: at main: MODE1 {st['MODE1']:#010x}, I6 {st['I6']:#x}, I7 {st['I7']:#x}, "
          f"M5..7 {st['M'][5:8]}, M13..15 {st['M'][13:16]}, L all 0: {not any(st['L'])}")
    check_start(st, syms, runtime)
    why = run_until(sim)
    print(f"{runtime}: stopped: {why}, {sim.cycles} cycles, {len(pairs)} operand pairs")
    check(why.startswith("IDLE"), f"{runtime}: ends in IDLE ({why})")
    status = s32(sim.rd(syms["___sharc_exit_status"]))
    check(status == 7, f"{runtime}: __sharc_exit_status {status}, want 7")
    order = [s32(sim.rd(syms["_order"] + k)) for k in range(s32(sim.rd(syms["_n_order"])))]
    check(order == [2, 1], f"{runtime}: atexit handlers ran in order {order}, want [2, 1]")

    differ = {"defined": [], "undefined": []}
    names = ("a / b", "a % b", "(unsigned) a / b", "(unsigned) a % b")
    for k, (a, b) in enumerate(pairs):
        want = model(a, b)
        got = (s32(sim.rd(syms["_out_q"] + k)), s32(sim.rd(syms["_out_r"] + k)),
               sim.rd(syms["_out_uq"] + k), sim.rd(syms["_out_ur"] + k))
        for i in range(4):
            if got[i] != want[i]:
                undefined = b == 0 or (i < 2 and a == INT_MIN and b == -1)
                differ["undefined" if undefined else "defined"].append(
                    f"{names[i]} with a={a} b={b}: {got[i]}, model {want[i]}")
    print(f"{runtime}: {4 * len(pairs)} results: {len(differ['defined'])} differ where C "
          f"defines the result, {len(differ['undefined'])} where it does not")
    for line in (differ["defined"] + differ["undefined"])[:12]:
        print("   " + line)
    check(not differ["defined"], f"{runtime}: results C defines")
    if runtime == "ours":
        check(not differ["undefined"], f"{runtime}: divide by zero and INT_MIN / -1 as documented")


def iop_trace(dump, steps):
    sim, syms = load(dump)
    writes = []
    base = sim.iop_wr

    def wr(a, v):
        writes.append((a, v & M32))
        return base(a, v)
    sim.iop_wr = wr
    got = run_until(sim, syms["_main"], steps)
    st = state(sim) if got is True else None
    left = steps - sim.cycles
    why = run_until(sim, None, left) if got is True else got
    return st, syms, writes, why, sim.cycles


def test_dsp(dumps, steps):
    traces = []
    for dump in dumps:
        st, syms, writes, why, cycles = iop_trace(dump, steps)
        check(st is not None, f"{dump}: main reached")
        if st:
            print(f"{dump}: at main: MODE1 {st['MODE1']:#010x}, I6 {st['I6']:#x}, "
                  f"I7 {st['I7']:#x}")
            check_start(st, syms, str(dump))
        print(f"{dump}: {cycles} steps ({why}), {len(writes)} IOP writes; the first: "
              + " ".join(f"{a:#x}={v:#x}" for a, v in writes[:6]))
        traces.append(writes)
    if len(traces) == 2:
        n = min(len(traces[0]), len(traces[1]))
        first = next((k for k in range(n) if traces[0][k] != traces[1][k]), None)
        print(f"IOP writes: {len(traces[0])} and {len(traces[1])}; the first {n} "
              + ("all the same" if first is None else f"differ from write {first}: "
                 f"{traces[0][first]} against {traces[1][first]}"))
        check(first is None and n > 0, "the same IOP writes in the same order")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--runtime", choices=build_dsp.RUNTIMES, default="ours")
    ap.add_argument("--random", type=int, default=1500)
    ap.add_argument("--dsp", nargs="+", type=Path, help="dsp.dump file(s) to run instead")
    ap.add_argument("--steps", type=int, default=3_000_000)
    args = ap.parse_args()
    if args.dsp:
        test_dsp(args.dsp, args.steps)
    else:
        test_prog(args.runtime, args.random)
    print(f"test_rt_sim: {checks} checks, {failed} failed")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
