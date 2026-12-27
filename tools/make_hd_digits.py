"""Make original beveled scoreboard digits for OpenBattleBlitz, using Python 3.9+.

The reference cast IDs identify the ten score and ten timer digits. The artwork
comes entirely from the geometry below. No game files, fonts or packages needed.
"""
import argparse
from pathlib import Path
import struct
import zlib

CONTENT = "3e7c90520298a32c458860a784ac9a7a9d752367"
SCORE = [(digit or 10, digit, 8, 17) for digit in range(10)]
CLOCK = [(115+i, digit, width, 33) for i, (digit, width) in enumerate(
    zip([7, 8, 9, 0, 1, 2, 3, 4, 5, 6], [17, 16, 16, 16, 10, 16, 16, 17, 17, 16]))]

# Seven segments in clockwise order starting at the top, then the center bar.
SEGMENTS = ["abcdef", "bc", "abdeg", "abcdg", "bcfg", "acdfg", "acdefg", "abc", "abcdefg", "abcdfg"]


def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind+data))


def glyph(digit, width, height, scale):
    score = height == 17
    w, h = width*scale, height*scale
    radius = 0.82 if score else 1.70
    left = 1.54 if score else 2.9
    right = width - left
    top = 1.6 if score else 3.1
    bottom = height - top
    mid = height/2
    bars = [(left,top,right,top), (right,top,right,mid), (right,mid,right,bottom),
            (left,bottom,right,bottom), (left,mid,left,bottom), (left,top,left,mid),
            (left,mid,right,mid)]
    strokes = [bars[ord(c)-97] for c in SEGMENTS[digit]]
    if digit == 1:
        x = width*0.57
        strokes = [(x,top,x,bottom), (left,top+radius*1.6,x,top), (left,bottom,right,bottom)]
    # Squared strokes with clipped outer corners, sampled at sixteen subpoints.
    segments = [(x,y,u-x,v-y,max(1.e-6,(u-x)**2+(v-y)**2)) for x,y,u,v in strokes]
    pixels = bytearray()
    for iy in range(h):
        pixels.append(0)  # unfiltered PNG row
        for ix in range(w):
            covered = surround = 0
            for sy in range(4):
                y = (iy + (sy+0.5)/4) / scale
                for sx in range(4):
                    x = (ix + (sx+0.5)/4) / scale
                    weight = 0
                    for x0, y0, dx, dy, length in segments:
                        u, v = x-x0, y-y0
                        t = min(1., max(0., (u*dx+v*dy)/length))
                        a, b = abs(u-t*dx), abs(v-t*dy)
                        if max(a,b) <= radius and a+b <= radius*1.28:
                            weight = 2
                            break
                        if not score and max(a,b) <= radius+1.10 and a+b <= (radius+1.10)*1.28:
                            weight = 1
                    covered += weight==2
                    surround += weight==1
            # Bright score on black and deep olive clock on the lighter timer disc.
            pos = iy / (h-1)
            color = (round(217-48*pos), round(247-35*pos), round(88-68*pos)) if score else (19, 25, 3)
            # The timer crosses the moving pie wedges. An outline protects each
            # numeral against both the black and green regions of the clock.
            if surround:
                color = tuple(round((i*covered+j*surround)/(covered+surround))
                              for i,j in zip(color,(211,235,59)))
            pixels.extend((*color, round(255*(covered+surround)/16)))
    ihdr = struct.pack(">2I5B", w, h, 8, 6, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",ihdr)+chunk(b"IDAT",zlib.compress(pixels,9))+chunk(b"IEND",b"")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="New output directory outside the checkout")
    parser.add_argument("--scale", type=int, choices=(2,3,4), default=2)
    args = parser.parse_args()
    args.directory.mkdir(parents=True, exist_ok=False)
    rows = [f"OBB-TEXTURES-1 {CONTENT} {args.scale}"]
    for member, digit, w, h in SCORE + CLOCK:
        path = args.directory / f"3-{member}.png"
        path.write_bytes(glyph(digit, w, h, args.scale))
        rows.append(f"3 {member}")
    (args.directory/"textures.txt").write_bytes(("\n".join(rows)+"\n").encode("ascii"))
    print(f"Created {len(rows)-1} textures in {args.directory}")


if __name__ == "__main__":
    main()
