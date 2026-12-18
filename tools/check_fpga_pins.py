#!/usr/bin/env python3
"""Check a new Open705 FPGA build's pins before ShackBox pins a release to it.

    python3 tools/check_fpga_pins.py            compare with the baseline
    python3 tools/check_fpga_pins.py --update   after the review: a new baseline

The FPGA design under fpga/ is Open705's (VA3BPF's): ShackBox does not
change it, it takes his builds as they come (docs/fpga/SHACKBOX.md). This
is ShackBox's own look at each new one: it records which balls his
designs drive and which way every pin goes, and reports any difference
from tools/fpga_pins_baseline.json, which was made from his design as
ShackBox last took it (2026-12-17). A difference is not a fault in his
design: he changes pins when the board calls for it. It is a line for a
person to read against docs/fpga/PINS.md before that build goes on a
radio, because a pin driven against another chip's output can damage the
board (docs/fpga/PLAN.md, "Rules"). When the lines have been read:
--update, in a commit of its own that says who looked.

What is recorded, and compared:

  the pin table     every ball of fpga/pins.csv: its bank, bank voltage,
                    pin name, net and direction
  every design      every top module fpga/build.py can build (an
                    fpga/rtl/<name>.sv with an fpga/quartus/<name>.sdc):
                    each port's name, direction (input, output, inout), the
                    ball build.py's own pin check places it on, that
                    ball's voltage and what the pin table says of it
  its tri-states    the top module's lines that let go of a pin (1'bz):
                    when a shared line is driven matters as much as
                    whether
  Quartus           the project-wide assignments build.py writes (unused
                    pins inputs with weak pull-ups, the configuration
                    pins after configuration, no INIT_DONE output) and
                    each design's pin assignments (ball, I/O standard,
                    drive strength)

Reported: an output or inout added, taken away, moved to another ball or
turned round; an input that became an output; a ball's direction changed
in the pin table; the weak pull-up rule gone; a new design with no
baseline; a changed input too. A changed timing file (.sdc) is only
noted: timing is not a pin.

The last line printed is "check_fpga_pins: N checks, M failed", the form
the firmware's test run adds up (make -C src test): a build of his with
other pins stops ShackBox's tests until someone has looked.

It needs only python3. It reads the sources; it does not look at a fitted
design or at a .BIN: the FPGATEST.BIN that goes on a radio must be built
from the very sources checked here (fpga/build.py's own second check,
against Quartus's fit report, refuses a bitstream whose pins differ from
them).
"""
import hashlib
import importlib.util
import json
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
FPGA = HERE.parent / "fpga"
BASELINE = HERE / "fpga_pins_baseline.json"
TABLE_COLUMNS = ("bank", "vccio", "pin", "net", "dir")


def load_build():
    """fpga/build.py as a module: its own port reader and pin check, so the
    test and the build can never disagree about what a port is."""
    spec = importlib.util.spec_from_file_location("fpga_build", FPGA / "build.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def designs():
    """Every top module build.py can build: it wants rtl/<name>.sv and
    quartus/<name>.sdc."""
    return sorted(p.stem for p in (FPGA / "quartus").glob("*.sdc")
                  if (FPGA / "rtl" / f"{p.stem}.sv").exists())


def tristates(path):
    """The lines of @path that let go of a pin, comments and spacing off."""
    text = re.sub(r"//[^\n]*|/\*.*?\*/", "", path.read_text(), flags=re.S)
    return [" ".join(line.split()) for line in text.splitlines() if "'bz" in line.lower()]


def snapshot():
    build = load_build()
    import csv
    rows = list(csv.DictReader(open(FPGA / "pins.csv", newline="")))
    snap = {
        "about": "made by tools/check_fpga_pins.py --update; do not edit by hand",
        "device": build.DEVICE,
        "pin_table": {r["ball"]: {c: r[c] for c in TABLE_COLUMNS} for r in rows},
        "designs": {},
    }
    tcl_global = None
    for name in designs():
        top = FPGA / "rtl" / f"{name}.sv"
        try:
            placed = build.place(build.ports_of(top, name))
        except SystemExit as e:         # build.py's own check refuses it
            snap["designs"][name] = {"refused": str(e)}
            continue
        ports = {}
        for direction, port, r in placed:
            ports[port] = {"direction": direction, "ball": r["ball"], "vccio": r["vccio"],
                           "table_dir": r["dir"]}
        tcl = build.project_tcl(name, placed, [], None).splitlines()
        pin_lines = sorted(t for t in tcl if t.startswith(("set_location_assignment",
                                                            "set_instance_assignment")))
        glob = sorted(t for t in tcl if t.startswith("set_global_assignment")
                      and "TOP_LEVEL_ENTITY" not in t)
        if tcl_global is None:
            tcl_global = glob
        elif glob != tcl_global:
            raise SystemExit(f"{name}: build.py's project-wide assignments differ between designs")
        snap["designs"][name] = {
            "ports": ports,
            "tristates": tristates(top),
            "quartus_pins": pin_lines,
            "sdc_sha256": hashlib.sha256((FPGA / "quartus" / f"{name}.sdc").read_bytes()
                                         .replace(b"\r\n", b"\n")).hexdigest(),
        }
    snap["quartus_global"] = tcl_global or []
    return snap


def driven(p):
    return p["direction"] != "input"


def compare(base, now):
    """(failures, notes): what differs between the baseline and the sources."""
    bad, notes = [], []
    if base.get("device") != now["device"]:
        bad.append(f"device: {base.get('device')} -> {now['device']}")

    bt, nt = base["pin_table"], now["pin_table"]
    for ball in sorted(set(bt) | set(nt)):
        if ball not in nt:
            bad.append(f"pins.csv: ball {ball} is gone")
        elif ball not in bt:
            bad.append(f"pins.csv: new ball {ball}")
        else:
            for c in TABLE_COLUMNS:
                if bt[ball][c] != nt[ball][c]:
                    bad.append(f"pins.csv: ball {ball} {c}: '{bt[ball][c]}' -> '{nt[ball][c]}'")

    gone = sorted(set(base["quartus_global"]) - set(now["quartus_global"]))
    new = sorted(set(now["quartus_global"]) - set(base["quartus_global"]))
    for t in gone:
        bad.append(f"build.py: project assignment gone: {t}")
    for t in new:
        bad.append(f"build.py: new project assignment: {t}")

    bd, nd = base["designs"], now["designs"]
    for name in sorted(set(bd) | set(nd)):
        if name not in nd:
            bad.append(f"{name}: the design is gone (its baseline stays until --update)")
            continue
        if name not in bd:
            outs = sorted(f"{p} ({v['ball']})" for p, v in nd[name].get("ports", {}).items()
                          if driven(v))
            bad.append(f"{name}: a new design with no baseline; it drives: "
                       + (", ".join(outs) or "nothing"))
            continue
        b, n = bd[name], nd[name]
        if "refused" in n:
            bad.append(f"{name}: build.py's pin check refuses it: {n['refused']}")
            continue
        if "refused" in b:
            bad.append(f"{name}: was refused in the baseline, builds now")
            continue
        for port in sorted(set(b["ports"]) | set(n["ports"])):
            old, cur = b["ports"].get(port), n["ports"].get(port)
            if old == cur:
                continue
            was_out = bool(old and driven(old))
            is_out = bool(cur and driven(cur))
            if not old:
                what = f"new {cur['direction']} on ball {cur['ball']}"
            elif not cur:
                what = f"{old['direction']} on ball {old['ball']} is gone"
            else:
                what = "; ".join(f"{k} '{old[k]}' -> '{cur[k]}'" for k in sorted(old)
                                 if old[k] != cur.get(k))
            kind = "DRIVEN PIN" if was_out or is_out else "input"
            bad.append(f"{name}: {kind} {port}: {what}")
        if b["tristates"] != n["tristates"]:
            for t in b["tristates"]:
                if t not in n["tristates"]:
                    bad.append(f"{name}: tri-state line gone or changed: {t}")
            for t in n["tristates"]:
                if t not in b["tristates"]:
                    bad.append(f"{name}: new or changed tri-state line: {t}")
            if sorted(b["tristates"]) == sorted(n["tristates"]):
                notes.append(f"{name}: the tri-state lines are in another order")
        for t in sorted(set(b["quartus_pins"]) - set(n["quartus_pins"])):
            bad.append(f"{name}: Quartus assignment gone: {t}")
        for t in sorted(set(n["quartus_pins"]) - set(b["quartus_pins"])):
            bad.append(f"{name}: new Quartus assignment: {t}")
        if b["sdc_sha256"] != n["sdc_sha256"]:
            notes.append(f"{name}: quartus/{name}.sdc differs from the baseline's (timing "
                         "constraints, not pins: look at it, then --update)")
    # one line a cause: a moved port shows as a port and as its assignments
    return list(dict.fromkeys(bad)), notes


def checks(base):
    """How many things of the baseline are compared: each ball, each
    project assignment, each design's ports, tri-state lines and pin
    assignments. The last line printed says so, in the form the
    firmware's test run adds up (src/Makefile, test)."""
    n = len(base["pin_table"]) + len(base["quartus_global"]) + 1       # 1: the device
    for d in base["designs"].values():
        n += len(d.get("ports", {})) + len(d.get("tristates", [])) + len(d.get("quartus_pins", []))
    return n


def main():
    now = snapshot()
    if sys.argv[1:] == ["--update"]:
        BASELINE.write_text(json.dumps(now, indent=1, sort_keys=True) + "\n", newline="\n")
        print(f"{BASELINE.name}: written ({len(now['designs'])} designs, "
              f"{len(now['pin_table'])} balls)")
        return 0
    if sys.argv[1:]:
        sys.exit(__doc__)
    if not BASELINE.exists():
        print(f"no {BASELINE}: nothing to compare with", file=sys.stderr)
        print("check_fpga_pins: 1 checks, 1 failed")
        return 1
    base = json.loads(BASELINE.read_text())
    bad, notes = compare(base, now)
    for t in notes:
        print("note:", t)
    if bad:
        print("FOR REVIEW: this Open705 FPGA build's pins differ from the one ShackBox "
              f"last took ({BASELINE.name}):", file=sys.stderr)
        for t in bad:
            print("  " + t, file=sys.stderr)
        print("Not a fault in his design by itself: each line is for a person to read against\n"
              "docs/fpga/PINS.md before this build goes on a radio. Then: --update, in its own commit.",
              file=sys.stderr)
        print(f"check_fpga_pins: {checks(base)} checks, {len(bad)} failed")
        return 1
    n_out = sum(1 for d in now["designs"].values() for p in d["ports"].values() if driven(p))
    n_in = sum(1 for d in now["designs"].values() for p in d["ports"].values() if not driven(p))
    print(f"FPGA pins as reviewed: {len(now['pin_table'])} balls, {len(now['designs'])} designs, "
          f"{n_out} driven ports and {n_in} inputs as in the baseline")
    print(f"check_fpga_pins: {checks(base)} checks, 0 failed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
