#!/usr/bin/env python3
"""Make WORLD.MAP, the world map page's picture, from Natural Earth.

    python3 tools/mkworldmap.py [-o WORLD.MAP] [--png map.png] [--cache DIR]

Natural Earth's 1:110m countries and lakes (public domain: "All versions
of Natural Earth raster + vector map data ... are in the public domain";
naturalearthdata.com/about/terms-of-use) are fetched once from the
natural-earth-vector repository at the tag below, checked by SHA-256, and
drawn 360 x 180 (a degree a pixel, equirectangular), each pixel the
majority of a 4 x 4 grid of samples: sea, land, polar land (Antarctica and
land past 66 degrees), the coast, the borders between countries, lakes.
The file's layout is src/app/world_map.h's; docs/PROVENANCE.md says where
the data came from.

Needs Pillow. Writes nothing but the output files (and the cache).
"""
import argparse
import hashlib
import json
import os
import struct
import sys
import urllib.request
import zlib

from PIL import Image, ImageDraw

TAG = "v5.1.2"
BASE = f"https://raw.githubusercontent.com/nvkelso/natural-earth-vector/{TAG}/geojson/"
FILES = {
    "ne_110m_admin_0_countries.geojson": "6866c877d39cba9c357620878839b336d569f8c662d3cfab4cb1dbe2d39c977f",
    "ne_110m_lakes.geojson": "eb02ecc86c82004fccbf979058bfabbbd6c2d07968c7844d38eb1c9152d2ffc9",
}

W, H = 360, 180
SS = 4                                  # samples a pixel, each way
MAGIC = b"SBWMAP1\n"

# the colours (day); the radio darkens them for the gray line and night
SEA, LAND, POLAR, COAST, BORDER, LAKE = range(6)
PALETTE = [
    (16, 44, 84),                       # sea
    (54, 104, 52),                      # land
    (150, 162, 164),                    # polar land
    (92, 150, 82),                      # coast: land beside the sea
    (128, 140, 92),                     # a border between countries
    (36, 78, 122),                      # lakes
]


def fetch(cache, name):
    path = os.path.join(cache, name)
    if not os.path.exists(path):
        os.makedirs(cache, exist_ok=True)
        print(f"fetching {BASE + name}", file=sys.stderr)
        with urllib.request.urlopen(BASE + name, timeout=60) as r:
            data = r.read()
        with open(path + ".part", "wb") as f:
            f.write(data)
        os.replace(path + ".part", path)
    with open(path, "rb") as f:
        data = f.read()
    got = hashlib.sha256(data).hexdigest()
    if got != FILES[name]:
        sys.exit(f"{name}: SHA-256 {got}, not {FILES[name]}: not the file this map was made from")
    return json.loads(data)


def rings(geometry):
    """Each polygon's outer ring and holes, as lists of (lon, lat)."""
    if geometry["type"] == "Polygon":
        yield geometry["coordinates"]
    elif geometry["type"] == "MultiPolygon":
        yield from geometry["coordinates"]


def to_px(ring):
    return [((lon + 180) * SS * W / 360, (90 - lat) * SS * H / 180) for lon, lat in ring]


def draw_features(features, fill_of):
    """An 'L' image SS times the map's size, each feature's polygons filled
    with fill_of(index, feature) (1..255), holes back to 0."""
    img = Image.new("L", (W * SS, H * SS), 0)
    d = ImageDraw.Draw(img)
    for i, f in enumerate(features):
        for poly in rings(f["geometry"]):
            d.polygon(to_px(poly[0]), fill=fill_of(i, f))
            for hole in poly[1:]:
                d.polygon(to_px(hole), fill=0)
    return img


def build(cache):
    countries = fetch(cache, "ne_110m_admin_0_countries.geojson")["features"]
    lakes = fetch(cache, "ne_110m_lakes.geojson")["features"]
    if len(countries) > 254:
        sys.exit("more countries than an 8-bit index holds")
    # each sample: 0 sea, else the country's number + 1
    who = draw_features(countries, lambda i, f: i + 1).load()
    lake = draw_features(lakes, lambda i, f: 1).load()
    antarctica = {i + 1 for i, f in enumerate(countries) if f["properties"].get("ADM0_A3") == "ATA"}

    land = [[False] * W for _ in range(H)]
    owner = [[0] * W for _ in range(H)]
    mixed = [[False] * W for _ in range(H)]
    in_lake = [[False] * W for _ in range(H)]
    for y in range(H):
        for x in range(W):
            counts = {}
            lk = 0
            for sy in range(SS):
                for sx in range(SS):
                    c = who[x * SS + sx, y * SS + sy]
                    counts[c] = counts.get(c, 0) + 1
                    lk += lake[x * SS + sx, y * SS + sy] != 0
            n_land = SS * SS - counts.get(0, 0)
            land[y][x] = n_land * 2 >= SS * SS
            if land[y][x]:
                owner[y][x] = max((c for c in counts if c), key=lambda c: counts[c])
                # a second country with a fair share of the pixel: a border
                mixed[y][x] = sum(1 for c, k in counts.items() if c and k >= 3) > 1
            in_lake[y][x] = land[y][x] and lk * 2 >= SS * SS

    px = [[SEA] * W for _ in range(H)]
    for y in range(H):
        lat = 90 - y - 0.5
        for x in range(W):
            if not land[y][x]:
                continue
            if in_lake[y][x]:
                px[y][x] = LAKE
                continue
            sea_by = any(0 <= y + dy < H and not land[y + dy][(x + dx) % W]
                         for dy, dx in ((-1, 0), (1, 0), (0, -1), (0, 1)))
            other = any(0 <= y + dy < H and land[y + dy][(x + dx) % W]
                        and owner[y + dy][(x + dx) % W] != owner[y][x]
                        for dy, dx in ((1, 0), (0, 1)))
            if sea_by:
                px[y][x] = COAST
            elif mixed[y][x] or other:
                px[y][x] = BORDER
            elif owner[y][x] in antarctica or abs(lat) > 66:
                px[y][x] = POLAR
            else:
                px[y][x] = LAND
    return px


def encode(px):
    out = bytearray(MAGIC)
    out += struct.pack("<HHB3x", W, H, len(PALETTE))
    for r, g, b in PALETTE:
        out += bytes((r, g, b))
    for row in px:
        x = 0
        while x < W:
            c = row[x]
            n = 1
            while x + n < W and row[x + n] == c and n < 271:
                n += 1
            if n < 16:
                out.append(c << 4 | (n - 1))
            else:
                out += bytes((c << 4 | 15, n - 16))
            x += n
    out += struct.pack("<I", zlib.crc32(bytes(out)) & 0xFFFFFFFF)
    return bytes(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("-o", "--out", default="WORLD.MAP")
    ap.add_argument("--png", help="also the map as a PNG, to look at")
    ap.add_argument("--cache", default=os.path.expanduser("~/.cache/open705/naturalearth-" + TAG))
    a = ap.parse_args()
    px = build(a.cache)
    data = encode(px)
    if len(data) > 64 * 1024:
        sys.exit(f"{len(data)} bytes: past the radio's 64 KB")
    with open(a.out, "wb") as f:
        f.write(data)
    print(f"{a.out}: {len(data)} bytes, CRC-32 {zlib.crc32(data) & 0xFFFFFFFF:08X}")
    if a.png:
        img = Image.new("RGB", (W, H))
        img.putdata([PALETTE[c] for row in px for c in row])
        img.save(a.png)


if __name__ == "__main__":
    main()
