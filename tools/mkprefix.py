#!/usr/bin/env python3
"""Make src/app/prefix_tab.c: callsign prefixes to approximate places.

    python3 tools/mkprefix.py [-o src/app/prefix_tab.c] [--cache DIR]

For the world map page's digital voice callers, who send no position: a
call's prefix gives its country, and the country a point to plot, marked
on the map as approximate.

- The prefixes: the ITU's allocation of international call sign series
  (Radio Regulations Appendix 42; public facts), written out below by
  hand, with the few territories amateurs set apart by their own prefixes
  (Alaska, Hawaii, the Canaries, ...).
- The points: Natural Earth's 1:110m countries' label points (LABEL_Y,
  LABEL_X; public domain, the file tools/mkworldmap.py checks), else, for
  countries too small for that scale, a point near the capital given here.
- The USA's ten call districts, Canada's and Australia's call areas by
  the call's digit: a point in each region's populated part, given here.
  Calls no longer follow the district everywhere (a US call stays when
  its holder moves), so these too are approximate.
"""
import argparse
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mkworldmap  # noqa: E402  (the same Natural Earth file, the same checks)

# (first, last, country): calls whose first len(first) characters lie in
# first..last; the ITU series. Countries by ISO 3166 alpha-2.
SERIES = """
2A 2Z GB; 3A 3A MC; 3B 3B MU; 3C 3C GQ; 3DA 3DM SZ; 3DN 3DZ FJ; 3E 3F PA; 3G 3G CL;
3H 3U CN; 3V 3V TN; 3W 3W VN; 3X 3X GN; 3Y 3Y NO; 3Z 3Z PL; 4A 4C MX; 4D 4I PH;
4J 4K AZ; 4L 4L GE; 4M 4M VE; 4N 4N RS; 4O 4O ME; 4P 4S LK; 4T 4T PE; 4V 4V HT;
4W 4W TL; 4X 4X IL; 4Z 4Z IL; 5A 5A LY; 5B 5B CY; 5C 5G MA; 5H 5I TZ; 5J 5K CO;
5L 5M LR; 5N 5O NG; 5P 5Q DK; 5R 5S MG; 5T 5T MR; 5U 5U NE; 5V 5V TG; 5W 5W WS;
5X 5X UG; 5Y 5Z KE; 6A 6B EG; 6C 6C SY; 6D 6J MX; 6K 6N KR; 6O 6O SO; 6P 6S PK;
6T 6U SD; 6V 6W SN; 6X 6X MG; 6Y 6Y JM; 6Z 6Z LR; 7A 7I ID; 7J 7N JP; 7O 7O YE;
7P 7P LS; 7Q 7Q MW; 7R 7R DZ; 7S 7S SE; 7T 7Y DZ; 7Z 7Z SA; 8A 8I ID; 8J 8N JP;
8O 8O BW; 8P 8P BB; 8Q 8Q MV; 8R 8R GY; 8S 8S SE; 8T 8Y IN; 8Z 8Z SA; 9A 9A HR;
9B 9D IR; 9E 9F ET; 9G 9G GH; 9H 9H MT; 9I 9J ZM; 9K 9K KW; 9L 9L SL; 9M 9M MY;
9N 9N NP; 9O 9T CD; 9U 9U BI; 9V 9V SG; 9W 9W MY; 9X 9X RW; 9Y 9Z TT;
A2 A2 BW; A3 A3 TO; A4 A4 OM; A5 A5 BT; A6 A6 AE; A7 A7 QA; A8 A8 LR; A9 A9 BH;
AA AL US; AM AO ES; AP AS PK; AT AW IN; AX AX AU; AY AZ AR;
B B CN; BV BV TW;
C2 C2 NR; C3 C3 AD; C4 C4 CY; C5 C5 GM; C6 C6 BS; C8 C9 MZ; CA CE CL; CF CK CA;
CL CM CU; CN CN MA; CO CO CU; CP CP BO; CQ CU PT; CV CX UY; CY CZ CA;
D2 D3 AO; D4 D4 CV; D5 D5 LR; D6 D6 KM; D7 D9 KR; DA DR DE; DS DT KR; DU DZ PH;
E2 E2 TH; E3 E3 ER; E4 E4 PS; E5 E5 CK; E6 E6 NU; E7 E7 BA; EA EH ES; EI EJ IE;
EK EK AM; EL EL LR; EM EO UA; EP EQ IR; ER ER MD; ES ES EE; ET ET ET; EU EW BY;
EX EX KG; EY EY TJ; EZ EZ TM;
F F FR;
G G GB;
H2 H2 CY; H3 H3 PA; H4 H4 SB; H6 H7 NI; H8 H9 PA; HA HA HU; HB HB CH; HC HD EC;
HE HE CH; HF HF PL; HG HG HU; HH HH HT; HI HI DO; HJ HK CO; HL HL KR; HM HM KP;
HN HN IQ; HO HP PA; HQ HR HN; HS HS TH; HT HT NI; HU HU SV; HW HY FR; HZ HZ SA;
I I IT;
J2 J2 DJ; J3 J3 GD; J4 J4 GR; J5 J5 GW; J6 J6 LC; J7 J7 DM; J8 J8 VC; JA JS JP;
JT JV MN; JW JX NO; JY JY JO; JZ JZ ID;
K K US;
L2 L9 AR; LA LN NO; LO LW AR; LX LX LU; LY LY LT; LZ LZ BG;
M M GB;
N N US;
OA OC PE; OD OD LB; OE OE AT; OF OJ FI; OK OL CZ; OM OM SK; ON OT BE; OU OW DK;
OX OX GL; OY OY FO; OZ OZ DK;
P2 P2 PG; P3 P3 CY; P4 P4 AW; P5 P5 KP; PA PI NL; PK PO ID; PP PY BR; PZ PZ SR;
R R RU;
S2 S3 BD; S5 S5 SI; S6 S6 SG; S7 S7 SC; S8 S8 ZA; S9 S9 ST; SA SM SE; SN SR PL;
SSA SSM EG; SSN STZ SD; SU SU EG; SV SZ GR;
T2 T2 TV; T3 T3 KI; T4 T4 CU; T5 T5 SO; T6 T6 AF; T7 T7 SM; T8 T8 PW; TA TC TR;
TD TD GT; TE TE CR; TF TF IS; TG TG GT; TH TH FR; TI TI CR; TJ TJ CM; TK TK FR;
TL TL CF; TM TM FR; TN TN CG; TO TQ FR; TR TR GA; TS TS TN; TT TT TD; TU TU CI;
TV TX FR; TY TY BJ; TZ TZ ML;
UA UI RU; UJ UM UZ; UN UQ KZ; UR UZ UA;
V2 V2 AG; V3 V3 BZ; V4 V4 KN; V5 V5 NA; V6 V6 FM; V7 V7 MH; V8 V8 BN; VA VG CA;
VH VN AU; VT VW IN; VX VY CA; VZ VZ AU;
W W US;
XA XI MX; XJ XO CA; XP XP GL; XQ XR CL; XS XS CN; XT XT BF; XU XU KH; XV XV VN;
XW XW LA; XY XZ MM;
Y2 Y9 DE; YA YA AF; YB YH ID; YI YI IQ; YJ YJ VU; YK YK SY; YL YL LV; YM YM TR;
YN YN NI; YO YR RO; YS YS SV; YT YU RS; YV YY VE;
Z2 Z2 ZW; Z3 Z3 MK; Z8 Z8 SS; ZA ZA AL; ZK ZM NZ; ZP ZP PY; ZR ZU ZA; ZV ZZ BR
"""

# territories and countries with amateur prefixes of their own (Fiji's 3D2
# is outside its ITU series), the first
# characters of the call through its digit; (first, last, place)
TERRITORIES = """
KH6 KH7 HI; NH6 NH7 HI; WH6 WH7 HI; AH6 AH7 HI;
KL0 KL9 AK; NL0 NL9 AK; WL0 WL9 AK; AL0 AL9 AK;
KP3 KP4 PR; NP3 NP4 PR; WP3 WP4 PR;
KH2 KH2 GU; NH2 NH2 GU; WH2 WH2 GU; AH2 AH2 GU;
EA8 EA8 IC; EB8 EB8 IC; EC8 EC8 IC; EA6 EA6 BAL; EB6 EB6 BAL; EC6 EC6 BAL;
CT3 CT3 MAD; CU0 CU9 AZO; HB0 HB0 LI; VP8 VP8 FK; VP9 VP9 BM; VR2 VR2 HK; ZB2 ZB2 GI;
3D2 3D2 FJ; VO1 VO1 NL1; VO2 VO2 NL2; VY1 VY1 YT; VY2 VY2 PEI; IS0 IS0 SAR; IT9 IT9 SIC
"""

# places given here (latitude, longitude): territories, and countries too
# small for 1:110m, near the capital
PLACES = {
    "HI": (20.8, -156.3), "AK": (61.2, -149.9), "PR": (18.2, -66.5), "GU": (13.4, 144.8),
    "IC": (28.3, -15.6), "BAL": (39.6, 2.9), "MAD": (32.7, -16.9), "AZO": (38.5, -28.0),
    "LI": (47.15, 9.55), "BM": (32.3, -64.8), "HK": (22.3, 114.2), "GI": (36.1, -5.35),
    "NL1": (48.5, -55.5), "NL2": (53.5, -60.5), "YT": (60.7, -135.1), "PEI": (46.3, -63.2),
    "SAR": (40.0, 9.0), "SIC": (37.5, 14.0),
    "MC": (43.73, 7.42), "MU": (-20.2, 57.5), "MT": (35.9, 14.45), "SG": (1.35, 103.8),
    "BH": (26.0, 50.55), "AD": (42.5, 1.5), "SM": (43.94, 12.46), "KN": (17.3, -62.7),
    "AG": (17.1, -61.8), "LC": (13.9, -61.0), "VC": (13.2, -61.2), "GD": (12.1, -61.7),
    "DM": (15.4, -61.4), "BB": (13.1, -59.6), "TO": (-21.1, -175.2), "WS": (-13.8, -172.0),
    "NR": (-0.5, 166.9), "TV": (-8.5, 179.2), "KI": (1.4, 173.0), "FM": (6.9, 158.2),
    "MH": (7.1, 171.4), "PW": (7.5, 134.6), "MV": (4.2, 73.5), "SC": (-4.6, 55.5),
    "KM": (-11.7, 43.3), "CV": (15.0, -23.6), "ST": (0.3, 6.7), "AW": (12.5, -70.0),
    "CK": (-21.2, -159.8), "NU": (-19.05, -169.9), "FO": (62.0, -6.8),
}

# regions by the call's first digit: the USA's call districts, Canada's
# VE/VA areas, Australia's VK states
REGIONS = {
    "US": [(41.0, -98.0), (43.5, -71.5), (41.5, -74.5), (40.0, -77.0), (33.5, -83.0),
           (32.0, -97.0), (37.0, -120.0), (42.0, -114.0), (40.5, -83.0), (41.5, -88.0)],
    "CA": [(63.0, -95.0), (45.0, -63.5), (47.0, -71.5), (44.5, -79.5), (50.0, -97.5),
           (52.0, -106.0), (53.0, -114.0), (49.5, -123.0), (62.5, -114.0), (46.0, -66.0)],
    "AU": [(-25.0, 134.0), (-35.3, 149.1), (-33.5, 150.5), (-37.5, 145.0), (-27.5, 152.5),
           (-34.9, 138.6), (-31.9, 115.9), (-42.0, 147.0), (-12.5, 130.8), (-25.0, 134.0)],
}


def parse(text):
    out = []
    for item in text.replace("\n", " ").split(";"):
        f = item.split()
        if f:
            if len(f) != 3 or len(f[0]) != len(f[1]) or f[0] > f[1]:
                sys.exit(f"bad entry {item!r}")
            out.append(tuple(f))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("-o", "--out", default="src/app/prefix_tab.c")
    ap.add_argument("--cache", default=os.path.expanduser("~/.cache/open705/naturalearth-" + mkworldmap.TAG))
    a = ap.parse_args()

    ne = {}
    for f in mkworldmap.fetch(a.cache, "ne_110m_admin_0_countries.geojson")["features"]:
        p = f["properties"]
        if p["ISO_A2_EH"] != "-99":
            ne[p["ISO_A2_EH"]] = (p["LABEL_Y"], p["LABEL_X"])

    ranges = parse(SERIES) + parse(TERRITORIES)
    names = sorted({r[2] for r in ranges})
    places, index = [], {}
    for n in names:
        index[n] = len(places)
        if n in PLACES:
            pt = PLACES[n]
        elif n in ne:
            pt = ne[n]
        else:
            sys.exit(f"{n}: no point")
        places.append((n, pt, n in REGIONS))
        for d, rp in enumerate(REGIONS.get(n, [])):
            places.append((f"{n} {d}", rp, False))
    if len(places) > 255:
        sys.exit("more places than a byte holds")
    # no two ranges of the same length may overlap: the longest match decides
    for i, r in enumerate(ranges):
        for s in ranges[i + 1:]:
            if len(r[0]) == len(s[0]) and not (r[1] < s[0] or s[1] < r[0]):
                sys.exit(f"{r} and {s} overlap")
    ranges.sort()

    lines = [
        "/* Generated by tools/mkprefix.py: do not edit. Callsign prefixes (the",
        " * ITU's series, a few territories) to approximate places (Natural",
        " * Earth's public-domain label points, or points given in the tool).",
        " * See prefix.h and docs/PROVENANCE.md. */",
        '#include "prefix.h"',
        "",
        f"const struct prefix_range prefix_ranges[{len(ranges)}] = {{",
    ]
    for lo, hi, n in ranges:
        lines.append(f'    {{ "{lo}", "{hi}", {index[n]} }},     /* {n} */')
    lines += ["};", "", f"const struct prefix_place prefix_places[{len(places)}] = {{"]
    for n, (lat, lon), reg in places:
        lines.append(f"    {{ {round(lat * 100)}, {round(lon * 100)}, {1 if reg else 0} }},     /* {n} */")
    lines += ["};", "", f"const int prefix_n_ranges = {len(ranges)};", ""]
    with open(a.out, "w") as f:
        f.write("\n".join(lines))
    print(f"{a.out}: {len(ranges)} ranges, {len(places)} places")


if __name__ == "__main__":
    main()
