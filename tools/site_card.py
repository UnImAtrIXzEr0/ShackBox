#!/usr/bin/env python3
r"""Put a ShackBox release's card files on the web installer site (site/card/).

    python3 tools/site_card.py firmware/dist/ShackBox-0.5.0.zip
    python3 tools/site_card.py --out /some/copy/of/site/card ShackBox-0.5.0.zip
    python3 tools/site_card.py --firmware /path/to/firmware ShackBox-0.5.0.zip

Copies from a zip made by firmware/tools/make_release.py, after checking each
file against the zip's own SHA256SUMS.txt:

    IC-705/BOOT.BIN, APP.BIN, DSPPROG.BIN, WORLD.MAP   ShackBox's card files
    IC-705/SPLASH.BMP                                  only if the release has one
    IC-705/APPS/NAME.BIN                               every app in the release (its SHA256SUMS.txt lists it)
    tools/hook/hook.bin                                our boot hook (site/install/js makes 705SDB40.dat with it)

and writes card/SHA256SUMS.txt (those files, the names as in the zip) and
card/VERSION.txt, which the page checks everything against. Every file goes
through firmware/tools/release.py's refusals first (Icom's names, the
package header, a DSP/FPGA flash image, the SHA-256 of Icom's FPGA.BIN and
DSPPROG.BIN) and its card checks (headers; DSPPROG.BIN's own check needs the
build folder, and make_release.py made it): the site must never hold an
Icom file.
Apps are checked as release.py checks them (an app's name, its header, app
block and image CRC). --firmware DIR takes release.py from DIR/tools (a
firmware tree; default: this checkout's firmware/).
Files a previous run put there are replaced, and a splash or app a previous
release had and this one has not is removed; nothing else in card/ is
touched. Standard library only.

Exit status: 0 copied, 1 usage, 2 refused (nothing written).
"""
import argparse
import hashlib
import re
import sys
import zipfile
from pathlib import Path

TOP = Path(__file__).resolve().parents[1]
release = None                          # firmware/tools/release.py, loaded by use_firmware()


def use_firmware(fw):
    """Load release.py from the firmware tree @fw."""
    global release
    sys.path.insert(0, str(Path(fw) / "tools"))
    import release as r  # noqa: E402
    release = r

CARD = ("IC-705/BOOT.BIN", "IC-705/APP.BIN", "IC-705/DSPPROG.BIN", "IC-705/WORLD.MAP")
OPTIONAL = ("IC-705/SPLASH.BMP",)
HOOK = "tools/hook/hook.bin"
APPS = "IC-705/APPS/"


def read_release(zip_path):
    """(version, {name: bytes}) of the site's files in the release zip; raises ValueError with the reasons."""
    with zipfile.ZipFile(zip_path) as z:
        names = z.namelist()
        tops = {n.split("/", 1)[0] for n in names}
        if len(tops) != 1:
            raise ValueError("not a make_release zip (one top folder ShackBox-<version>/ expected)")
        top = tops.pop()
        m = re.fullmatch(r"ShackBox-(.+)", top)
        if not m or not release.VERSION.fullmatch(m.group(1)):
            raise ValueError("not a make_release zip: top folder %r" % top)
        get = lambda n: z.read(top + "/" + n) if top + "/" + n in names else None  # noqa: E731
        sums_text = get("SHA256SUMS.txt")
        if sums_text is None:
            raise ValueError("the zip has no SHA256SUMS.txt")
        sums = {}
        for line in sums_text.decode().splitlines():
            s = re.fullmatch(r"([0-9a-f]{64}) [ *](.+)", line.strip())
            if s:
                sums[s.group(2)] = s.group(1)
        files, why = {}, []
        apps = sorted(set(k for k in sums if k.startswith(APPS))
                      | set(k[len(top) + 1:] for k in names if k.startswith(top + "/" + APPS) and not k.endswith("/")))
        for n in CARD + (HOOK,) + OPTIONAL + tuple(apps):
            data = get(n)
            if data is None:
                if n not in OPTIONAL:
                    why.append("%s: missing from the zip" % n)
                continue
            if sums.get(n) != hashlib.sha256(data).hexdigest():
                why.append("%s: does not match the zip's SHA256SUMS.txt" % n)
            why += ["%s: %s" % (n, w) for w in release.icom_reasons(n, data)]
            # the card checks; DSPPROG.BIN's (a dsp.dump next to it) was made by make_release
            # when it built the zip, and Icom's own DSPPROG.BIN is refused by its SHA-256 above
            if n.startswith("IC-705/"):
                if n != "IC-705/DSPPROG.BIN":
                    why += ["%s: %s" % (n, w) for w in release.card_reasons(n[len("IC-705/"):], Path(n), data)]
            elif len(data) > release.HOOK_MAX:
                why.append("%s: %d bytes, more than the hook's room (%d)" % (n, len(data), release.HOOK_MAX))
            files[n] = data
        if why:
            raise ValueError("\n  ".join(why))
        return m.group(1), files


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("zip", help="a release zip from firmware/tools/make_release.py")
    ap.add_argument("--out", default=str(TOP / "site" / "card"), help="the site's card folder (site/card/)")
    ap.add_argument("--firmware", default=str(TOP / "firmware"), help="the firmware tree whose tools/release.py checks")
    a = ap.parse_args(argv)
    use_firmware(a.firmware)
    try:
        version, files = read_release(a.zip)
    except (ValueError, OSError, zipfile.BadZipFile) as e:
        print("site_card: refused, nothing written:\n  %s" % e, file=sys.stderr)
        return 2
    out = Path(a.out)
    for n in OPTIONAL:                      # a splash left from an earlier release must not linger
        if n not in files and (out / n).is_file():
            (out / n).unlink()
    if (out / APPS).is_dir():               # nor an app this release does not have
        for p in (out / APPS).iterdir():
            if p.is_file() and APPS + p.name not in files:
                p.unlink()
    for n, data in files.items():
        p = out / n
        p.parent.mkdir(parents=True, exist_ok=True)
        tmp = p.with_name(p.name + ".part")
        tmp.write_bytes(data)
        tmp.replace(p)
    sums = "".join("%s  %s\n" % (hashlib.sha256(d).hexdigest(), n) for n, d in files.items())
    (out / "SHA256SUMS.txt").write_text(sums, newline="\n")
    (out / "VERSION.txt").write_text(version + "\n", newline="\n")
    print("site_card: ShackBox %s into %s" % (version, out))
    for n, d in files.items():
        print("  %-24s %9d bytes" % (n, len(d)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
