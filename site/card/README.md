# site/card/: the release's card files for the web installer

Empty on purpose until a release is published. The web installer
(`site/install/index.html`) fetches ShackBox's own card files from here, checks
them against `SHA256SUMS.txt`, and makes the card with them. Until they are
here, the page says it has no release files and points to the release zip
and `shackbox-setup`.

To fill it from a release zip made by `firmware/tools/make_release.py`:

    python3 tools/site_card.py firmware/dist/ShackBox-<version>.zip

That copies `IC-705/BOOT.BIN`, `APP.BIN`, `DSPPROG.BIN`, `WORLD.MAP` (and
`SPLASH.BMP` if the release has one) and `tools/hook/hook.bin`, each checked
against the zip's own SHA256SUMS.txt and through `firmware/tools/release.py`'s
refusals, and writes `SHA256SUMS.txt` and `VERSION.txt` here. Commit them
with the release.

**Never put an Icom file here** (`705E140.dat`, `FPGA.BIN`, `705SDB40.dat`,
anything made from Icom's firmware): users make those from their own copy, in
their own browser. `site_card.py` refuses them.
