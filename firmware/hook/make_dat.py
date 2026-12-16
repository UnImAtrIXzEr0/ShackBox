"""Add the SD-boot hook to an official IC-705 firmware package.

    python3 make_dat.py 705E140.dat hook.bin 705SDB40.dat

Changes only the 64 KiB bootstrap inside the package, in three places, the
way sq6emm's custom firmware hooks the same loader:
  0x0088  loader copy length 0x9BC -> 0x9C4, so the stub below reaches RAM
  0x49BC  8-byte stub: ldr pc, =0x18005000 (the hook, run from flash)
  0x4944  loader `bl 0x200045F4` (select slot, decompress) -> `bl 0x200049BC`
and puts hook.bin at bootstrap 0x5000. The main image, the slot marker tag at
0x4F00 and the trailing FF bytes are untouched. Refuses anything but the known
stock bootstrap and any byte it would overwrite that is not what it expects.

The result is decoded back and every container check must read True, with
one exception: a package listed in AUX_OMITTED_PACKAGES (705J140.dat, the
Japanese 1.40 package, by SHA-256) has no aux1+aux2 group, only a zeroed MD5
placeholder (decoder/IC705_DAT_FORMAT.md), and for it alone the auxiliary
check may read 'omitted_zero_placeholder'. Its bootstrap must still be the
stock one. 705J140.dat is untested on a radio.

Installing the result rewrites the radio's bootstrap: a power cut while that
happens, or a fault in the hook, leaves a radio that only a flash programmer
can recover. Test in the emulator first and keep a full flash backup.
"""
import hashlib
import struct
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "decoder"))
from ic705_decode import decode_file, feedback_decode, feedback_encode, feedback_reverse  # noqa: E402

STOCK_BOOTSTRAP_MD5 = "9f97d0004c205a5d5bb247578098e153"   # IC-705 E/J 1.40 and 1.41
HOOK_AT, HOOK_END = 0x5000, 0xFF00
MAIN = slice(0x64, 0x9C0064)
# Icom packages without the aux1+aux2 group (a zeroed MD5 placeholder in its
# place), by SHA-256 of the whole file: only these may read
# 'omitted_zero_placeholder' for the auxiliary check. Facts about Icom's
# public files only, no Icom data.
AUX_OMITTED_PACKAGES = {
    "2522f62211ad5fdb313e793f94bb0574a22327660bdbde47ba9124f424114e45": "705J140.dat (J 1.40, untested on a radio)",
}


def container_refusal(checks, package_sha256, aux_omitted=AUX_OMITTED_PACKAGES):
    """None if the decoded-back container @checks of a hook package made from
    the package whose SHA-256 is @package_sha256 are good, else the reason.
    Every check must be True; only the auxiliary check of a package in
    @aux_omitted may instead be exactly 'omitted_zero_placeholder'."""
    for name, value in checks.items():
        if value is True:
            continue
        if name == "auxiliary" and value == "omitted_zero_placeholder" and package_sha256 in aux_omitted:
            continue
        return f"container checks failed {checks}"
    return None


def patch(boot, at, old, new):
    if boot[at:at + len(old)] != old:
        raise ValueError(f"bootstrap {at:#x}: expected {old.hex()}, found {boot[at:at + len(old)].hex()}")
    boot[at:at + len(new)] = new


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    src, hook_file, out = map(Path, sys.argv[1:])
    raw = bytearray(src.read_bytes())
    package_sha256 = hashlib.sha256(raw).hexdigest()
    hook = hook_file.read_bytes()
    if hashlib.md5(raw[MAIN]).digest() != raw[0x9C0064:0x9C0074]:
        sys.exit("make_dat: the package's main MD5 does not check")
    _, iv = feedback_reverse(raw[0x64:0x10064], 0x64)
    body, _ = feedback_decode(raw[MAIN], 0x64, iv)
    body = bytearray(body)
    if hashlib.md5(body[:0x10000]).hexdigest() != STOCK_BOOTSTRAP_MD5:
        sys.exit("make_dat: not the known stock bootstrap; refusing")
    if HOOK_AT + len(hook) > HOOK_END:
        sys.exit(f"make_dat: hook.bin is {len(hook)} bytes, more than {HOOK_END - HOOK_AT}")

    boot = body[:0x10000]
    patch(boot, 0x0088, struct.pack("<I", 0x9BC), struct.pack("<I", 0x9C4))
    patch(boot, 0x49BC, b"\xff" * 8, struct.pack("<II", 0xE51FF004, 0x18005000))
    patch(boot, 0x4944, struct.pack("<I", 0xEBFFFF2A), struct.pack("<I", 0xEB00001C))
    patch(boot, HOOK_AT, b"\xff" * len(hook), hook)
    if boot[0x4F00:0x4F10] != b"SX4075 V0.10-000" or boot[HOOK_END:] != b"\xff" * (0x10000 - HOOK_END):
        sys.exit("make_dat: marker tag or trailing FF disturbed")
    body[:0x10000] = boot

    stored, _ = feedback_encode(bytes(body), 0x64, iv)
    raw[MAIN] = stored
    raw[0x9C0064:0x9C0074] = hashlib.md5(stored).digest()
    out.write_bytes(raw)

    try:
        with tempfile.TemporaryDirectory() as d:     # decode it back: container, IV, images
            m = decode_file(out, Path(d) / "x")
            why = container_refusal(m["container_checks"], package_sha256)
            if why:
                sys.exit(f"make_dat: {why}")
            if (Path(d) / "x" / "bootstrap.bin").read_bytes() != bytes(boot):
                sys.exit("make_dat: decoded bootstrap differs")
    except BaseException:
        out.unlink(missing_ok=True)              # never leave a refused package where it could be used
        raise
    print(f"{out}: hook {len(hook)} bytes, md5 {hashlib.md5(raw).hexdigest()}, "
          f"sha256 {hashlib.sha256(raw).hexdigest()}")


if __name__ == "__main__":
    main()
