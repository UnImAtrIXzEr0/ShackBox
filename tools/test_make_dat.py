#!/usr/bin/env python3
"""Host test of hook/make_dat.py's re-check rule for packages without aux parts.

    python3 tools/test_make_dat.py

Icom's Japanese package 705J140.dat has no aux1+aux2 group: its container
holds a zeroed MD5 placeholder there, which the decoder reports as
'omitted_zero_placeholder' instead of True. make_dat.py accepts that one
value, for that one check, only for a package it knows by SHA-256 to be
laid out that way; every other package must still read True everywhere.

Made-up containers only (Icom's layout, made-up bytes): no Icom file is read
or needed. Prints "test_make_dat: N checks, M failed" as the other tests do.
"""
import hashlib
import importlib.util
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent
sys.path.insert(0, str(REPO / "decoder"))
import extract_streams  # noqa: E402

spec = importlib.util.spec_from_file_location("make_dat", REPO / "hook" / "make_dat.py")
M = importlib.util.module_from_spec(spec)
spec.loader.exec_module(M)

J140 = "2522f62211ad5fdb313e793f94bb0574a22327660bdbde47ba9124f424114e45"   # 705J140.dat
E140 = "132383f8388641d02d0fadaccf9878d01a1960fa77a028328f0eb33dcfbc147b"   # 705E140.dat

checks = failed = 0


def ok(cond, what):
    global checks, failed
    checks += 1
    if not cond:
        failed += 1
        print("FAIL: " + what)


def container(aux=True, aux_digest=None):
    """A made-up container in Icom's layout: main, aux1+aux2 (or none), DSP, WLAN."""
    main = bytes(range(256)) * 8
    aux1, aux2 = (b"\x11" * 300, b"\x22" * 200) if aux else (b"", b"")
    dsp, wlan = b"\x33" * 500, b"\x44" * 400
    h = bytearray(0x64)
    h[:4] = b"D\x00wU"
    h[4:16] = b"4.52-J001.00"
    struct.pack_into("<IIIIIIIIIII", h, 0x38, len(main), 0, 0, len(aux1), len(aux1), len(aux2), len(aux2),
                     len(dsp), len(dsp), len(wlan), len(wlan))
    group = aux1 + aux2
    if aux_digest is None:
        aux_digest = hashlib.md5(group).digest() if group else bytes(16)
    return (bytes(h) + main + hashlib.md5(main).digest() + group + aux_digest
            + dsp + hashlib.md5(dsp).digest() + wlan + hashlib.md5(wlan).digest() + b"@u")


def main():
    # the made-up containers decode as the real ones do
    with_aux = extract_streams.parse(container(aux=True))["checks"]
    no_aux = extract_streams.parse(container(aux=False))["checks"]
    ok(all(v is True for v in with_aux.values()), "a container with aux parts: every check True: %s" % with_aux)
    ok(no_aux["auxiliary"] == "omitted_zero_placeholder" and all(v is True for k, v in no_aux.items()
                                                                  if k != "auxiliary"),
       "a container without aux parts (as 705J140.dat): the placeholder, the rest True: %s" % no_aux)
    try:
        extract_streams.parse(container(aux=False, aux_digest=b"\x01" + bytes(15)))
        ok(False, "a non-zero placeholder: refused by the decoder")
    except ValueError as e:
        ok("not zero" in str(e), "a non-zero placeholder: refused by the decoder (%s)" % e)

    # the list: 705J140.dat 1.40 only, by its SHA-256
    ok(set(M.AUX_OMITTED_PACKAGES) == {J140}, "make_dat knows one package without aux parts, 705J140.dat: %s"
       % sorted(M.AUX_OMITTED_PACKAGES))
    ok(E140 not in M.AUX_OMITTED_PACKAGES, "705E140.dat is not on that list")

    # the rule
    ok(M.container_refusal(no_aux, J140) is None, "no aux parts, the J 1.40 package: accepted")
    for what, sha in [("705E140.dat's", E140), ("an unknown", hashlib.sha256(container(aux=False)).hexdigest()),
                      ("an empty", ""), ("a J hash with one character changed", J140[:-1] + "f")]:
        why = M.container_refusal(no_aux, sha)
        ok(why is not None and "container checks failed" in why and "omitted_zero_placeholder" in why,
           "no aux parts, %s SHA-256: refused: %s" % (what, why))
    ok(M.container_refusal(no_aux, J140, aux_omitted={}) is not None, "no aux parts, an empty list: refused")
    ok(M.container_refusal(with_aux, E140) is None, "aux parts, 705E140.dat: accepted (every check True)")
    ok(M.container_refusal(with_aux, "0" * 64) is None, "aux parts, any package: every check True is accepted, as before")
    ok(M.container_refusal(with_aux, J140) is None, "aux parts, the J hash: every check True is accepted")
    for what, bad in [("the DSP check False", dict(no_aux, dsp=False)),
                      ("the main check False", dict(no_aux, main=False)),
                      ("the WLAN check missing a True", dict(no_aux, wlan="omitted_zero_placeholder")),
                      ("the main check the placeholder", dict(no_aux, main="omitted_zero_placeholder")),
                      ("another aux value", dict(no_aux, auxiliary="something_else")),
                      ("aux False", dict(no_aux, auxiliary=False)),
                      ("aux a truthy non-True", dict(no_aux, auxiliary=1))]:
        ok(M.container_refusal(bad, J140) is not None, "the J hash, %s: refused" % what)
        ok(M.container_refusal(bad, E140) is not None, "705E140.dat, %s: refused" % what)
    ok(M.container_refusal(dict(with_aux, auxiliary="omitted_zero_placeholder"), E140) is not None,
       "705E140.dat must read True for aux: the placeholder refused")

    print("test_make_dat: %d checks, %d failed" % (checks, failed))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
