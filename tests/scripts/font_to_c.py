#!/usr/bin/env python3
"""Convert a TTF font into a C byte array header (src/font_data.h).

Usage: python3 tests/scripts/font_to_c.py <font.ttf> <identifier> <out.h>
"""
import sys

def main():
    if len(sys.argv) != 4:
        print(__doc__)
        return 1
    path, ident, out = sys.argv[1], sys.argv[2], sys.argv[3]
    data = open(path, "rb").read()
    with open(out, "w") as f:
        f.write("// Auto-generated from %s by tests/scripts/font_to_c.py —\n" % path.split("/")[-1])
        f.write("// do not edit. Orbitron by Matt McInerney, SIL OFL 1.1 (licenses/OFL-Orbitron.txt).\n")
        f.write("#ifndef NF_FONT_DATA_H\n#define NF_FONT_DATA_H\n\n")
        f.write("static const unsigned char %s[%d] = {\n" % (ident, len(data)))
        for i in range(0, len(data), 20):
            f.write("    " + ", ".join("0x%02x" % b for b in data[i:i+20]) + ",\n")
        f.write("};\nstatic const unsigned int %s_len = %d;\n\n" % (ident, len(data)))
        f.write("#endif // NF_FONT_DATA_H\n")
    print("wrote %s (%d bytes of font data)" % (out, len(data)))
    return 0

if __name__ == "__main__":
    sys.exit(main())
