#!/usr/bin/env python3
"""Verify the original ROM against the recorded fingerprint (Stage 7).

Usage: python -I tools/verify_rom.py [path-to-rom]
Exit code 0 = ROM matches, 1 = mismatch.
"""
import hashlib
import sys
import zlib

EXPECTED = {
    "size": 16384,
    "crc32": "8873EF51",
    "md5": "F1A4D62D9BA965335FA13354A6264623",
    "sha1": "EE4B3C6F08AA9FDFAB532EEC98136306B6923F75",
    "sha256": "5097B4763EEFD8650781698E36B68BC0C9AE0863916312E6FA4364E4DA104080",
}


def main(path):
    data = open(path, "rb").read()
    actual = {
        "size": len(data),
        "crc32": "%08X" % (zlib.crc32(data) & 0xFFFFFFFF),
        "md5": hashlib.md5(data).hexdigest().upper(),
        "sha1": hashlib.sha1(data).hexdigest().upper(),
        "sha256": hashlib.sha256(data).hexdigest().upper(),
    }
    ok = True
    for key, want in EXPECTED.items():
        good = actual[key] == want
        ok &= good
        print("%-7s %s  %s" % (key, "PASS" if good else "FAIL", actual[key]))
    print("RESULT:", "ROM matches recorded fingerprint" if ok else "ROM DOES NOT MATCH")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1] if len(sys.argv) > 1 else "Pac-Man.a52"))
