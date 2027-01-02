"""Convert a retail debugger dump at 0x4734E0 to body-center CSV.

At this point 0x4733F0 has filled the AnimRagdollNode's 0x30-byte records.
Each record begins with a 4-float body position and a 4-float orientation.
The debugger log must contain blocks in this form:

    RAG_BEGIN <node address in hex> <body count in decimal>
    <the count * 12 dwords from `dd poi(@ebx+0x30)`>
    RAG_END

The address is also the instance key for matching consecutive samples. Keep
the log and output CSV in the private research workspace.
"""

import argparse
import csv
import re
import struct
from collections import defaultdict
from pathlib import Path


BEGIN = re.compile(r"RAG_BEGIN\s+([0-9a-fA-F`]+)\s+(\d+)")
WORD = re.compile(r"^[0-9a-fA-F`]+\s+((?:[0-9a-fA-F]{8}\s*)+)$")


def floating(word: int) -> float:
    return struct.unpack("<f", struct.pack("<I", word))[0]


def convert(source: Path, target: Path) -> None:
    samples = defaultdict(int)
    lines = source.read_text(encoding="utf-8-sig", errors="replace").splitlines()
    with target.open("w", newline="", encoding="utf-8") as stream:
        out = csv.writer(stream)
        out.writerow(("instance", "sample", "body", "center_x", "center_y", "center_z",
                      "body_qx", "body_qy", "body_qz", "body_qw", "parent"))
        index = 0
        while index < len(lines):
            match = BEGIN.match(lines[index].strip())
            index += 1
            if not match:
                continue
            node, count = match.group(1).replace("`", ""), int(match.group(2))
            if not 1 <= count <= 24:
                raise ValueError(f"invalid body count {count}")
            words = []
            while index < len(lines) and "RAG_END" not in lines[index]:
                row = WORD.search(lines[index].strip())
                if row:
                    words.extend(int(word, 16) for word in row.group(1).split())
                index += 1
            if index == len(lines) or len(words) != count * 12:
                raise ValueError(f"incomplete body dump for node {node}: {len(words)} of {count * 12} words")
            index += 1
            for body in range(count):
                record = words[body * 12:(body + 1) * 12]
                out.writerow((node, samples[node], body, *(floating(word) for word in record[:3]),
                              *(floating(word) for word in record[4:8]),
                              struct.unpack("<i", struct.pack("<I", record[8]))[0]))
            samples[node] += 1


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("csv", type=Path)
    args = parser.parse_args()
    convert(args.log, args.csv)


if __name__ == "__main__":
    main()
