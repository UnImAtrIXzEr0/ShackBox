#!/usr/bin/env python3
"""The room left in APP.BIN's 6 MB (src/rtos/app.ld): from the end of .bss
(__bss_used) to the MMU table at the top (__mmu_table). Printed every
build; under the minimum the build fails, so that a merge that eats it
up is seen at once, not when the next one no longer links.

    ram_margin.py NM ELF MIN_BYTES
"""
import subprocess
import sys


def symbols(nm, elf, names):
    out = subprocess.run([nm, elf], check=True, capture_output=True, text=True).stdout
    found = {}
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 3 and parts[2] in names:
            found[parts[2]] = int(parts[0], 16)
    missing = [n for n in names if n not in found]
    if missing:
        sys.exit(f"ram_margin: {elf} has no {', '.join(missing)}")
    return found


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__.strip().splitlines()[-1].strip())
    nm, elf, least = sys.argv[1], sys.argv[2], int(sys.argv[3], 0)
    s = symbols(nm, elf, ["__bss_used", "__mmu_table"])
    room = s["__mmu_table"] - s["__bss_used"]
    print(f"RAM: .bss ends at {s['__bss_used']:#010x}, {room} bytes ({room / 1024:.1f} KB) "
          f"free below the MMU table at {s['__mmu_table']:#010x}; at least {least} needed")
    if room < least:
        sys.exit(f"ram_margin: only {room} bytes free in the 6 MB, under {least}: "
                 "make room before adding more (src/rtos/app.ld, src/Makefile RAM_MARGIN)")


if __name__ == "__main__":
    main()
