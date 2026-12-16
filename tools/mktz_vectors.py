#!/usr/bin/env python3
"""Test vectors for the automatic UTC offset (src/tests/tz_vectors.h): for
every zone in tools/mktz.py, its UTC offset from the IANA tz database as
the PC's Python has it (zoneinfo, the system's tzdata), so that
tests/test_tz.c checks tz.c's rules and tz_tab.c's standard offsets
against the database itself.

    python3 tools/mktz_vectors.py

For each zone: 15 December 2026, and 15 January and 15 July 2027-2030, at
12:00 UTC, and each change of offset from December 2026 to the end of 2030
(the minute before and the minute of it): tools/mktz.py has the zones as
they are from this firmware on, not their history. Zones whose changes
tz.c does not follow by design would go in SKIP_CHANGES (none now: Morocco
has kept +00 all year since 2026-09-20). The made file is committed: the
tests need no tzdata.
"""
import datetime
import os
import sys
import zoneinfo

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import mktz  # noqa: E402

OUT = os.path.join(HERE, "..", "src", "tests", "tz_vectors.h")
YEARS = range(2026, 2031)
# the zones as they are from this firmware on (tools/mktz.py): no earlier
FROM = datetime.datetime(2026, 12, 1, tzinfo=datetime.timezone.utc)
UTC = datetime.timezone.utc
SKIP_CHANGES = set()


def offset_min(z, t):
    return int(t.astimezone(z).utcoffset().total_seconds() // 60)


def changes(z):
    """the instants (UTC, to the minute) where @z's offset changes in YEARS"""
    out = []
    t = FROM
    end = datetime.datetime(YEARS[-1] + 1, 1, 1, tzinfo=UTC)
    step = datetime.timedelta(hours=6)
    prev = offset_min(z, t)
    while t < end:
        n = t + step
        o = offset_min(z, n)
        if o != prev:
            lo, hi = t, n                  # offset(lo) == prev, offset(hi) != prev
            while hi - lo > datetime.timedelta(minutes=1):
                mid = lo + (hi - lo) / 2
                mid = mid.replace(second=0, microsecond=0)
                if mid <= lo:
                    mid = lo + datetime.timedelta(minutes=1)
                if offset_min(z, mid) == prev:
                    lo = mid
                else:
                    hi = mid
            out.append(hi)
            prev = o
        t = n
    return out


def main():
    try:
        version = open("/usr/share/zoneinfo/tzdata.zi").readline().strip().lstrip("# ")
    except OSError:
        version = "unknown version"
    rows = []
    names = []
    for zid, (name, _q, _rule) in mktz.ZONES.items():
        if name in names:
            continue
        names.append(name)
        z = zoneinfo.ZoneInfo(name)
        times = []
        times.append(datetime.datetime(2026, 12, 15, 12, tzinfo=UTC))
        for y in YEARS[1:]:
            times.append(datetime.datetime(y, 1, 15, 12, tzinfo=UTC))
            times.append(datetime.datetime(y, 7, 15, 12, tzinfo=UTC))
        if name not in SKIP_CHANGES:
            for c in changes(z):
                times.append(c - datetime.timedelta(minutes=1))
                times.append(c)
        for t in sorted(set(times)):
            rows.append(f'    {{ "{name}", {t.year}, {t.month}, {t.day}, {t.hour}, {t.minute}, '
                        f'{offset_min(z, t)} }},')
    text = "\n".join([
        f"/* Made by tools/mktz_vectors.py from the IANA tz database ({version}, the",
        " * PC's zoneinfo): each zone's UTC offset, minutes, at a UTC time; mid",
        " * January, mid July and each side of each change, 2026-12 to 2030. */",
        "static const struct tz_vector {",
        "    const char *zone;",
        "    int y, mo, d, hh, mm;",
        "    int offset_min;",
        "} tz_vectors[] = {",
        *rows,
        "};",
        "",
    ])
    with open(OUT, "w") as f:
        f.write(text)
    print(f"mktz_vectors: {len(rows)} vectors, {len(names)} zones ({version}) -> {OUT}")


if __name__ == "__main__":
    main()
