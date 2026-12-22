#!/usr/bin/env python3
"""Make the QR code image used on the printable quick start guide.

Usage: python3 tools/make_qr.py [url] [-o out.svg]
Needs the `qrcode` package (pip install qrcode).
"""
import argparse
import qrcode
import qrcode.image.svg

DEFAULT_URL = "https://jeepnjonny.github.io/esp32-allstar/"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("url", nargs="?", default=DEFAULT_URL)
    ap.add_argument("-o", "--output", default="docs/images/qr-docs.svg")
    args = ap.parse_args()

    img = qrcode.make(
        args.url,
        image_factory=qrcode.image.svg.SvgPathImage,
        box_size=10,
        border=2,
        error_correction=qrcode.constants.ERROR_CORRECT_M,
    )
    with open(args.output, "wb") as f:
        img.save(f)
    print(f"Wrote {args.output} for {args.url}")


if __name__ == "__main__":
    main()
