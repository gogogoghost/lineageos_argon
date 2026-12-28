#!/usr/bin/env python3
"""Create a whole-file signed Android OTA zip accepted by Argon Lineage Recovery."""
import pathlib
import struct
import subprocess
import sys
import tempfile
import zipfile


FOOTER_SIZE = 6
COMMENT_PREFIX = b"signed by SignApk\x00"


def sign_zip(unsigned_path: pathlib.Path, out_path: pathlib.Path, key_pem: pathlib.Path, cert_pem: pathlib.Path) -> None:
    raw = unsigned_path.read_bytes()
    if len(raw) < 22 or raw[-22:-18] != b"PK\x05\x06":
        raise SystemExit("Input zip must end with a standard EOCD and empty comment")
    # Signed payload covers everything up to (and excluding) the 2-byte comment length field.
    payload = raw[:-2]

    with tempfile.TemporaryDirectory() as td:
        tdp = pathlib.Path(td)
        pay_file = tdp / "payload.bin"
        sig_file = tdp / "sig.der"
        pay_file.write_bytes(payload)
        subprocess.run(
            [
                "openssl", "cms", "-sign", "-binary", "-noattr", "-md", "sha256",
                "-signer", str(cert_pem), "-inkey", str(key_pem),
                "-in", str(pay_file), "-outform", "DER", "-out", str(sig_file),
            ],
            check=True,
        )
        sig_der = sig_file.read_bytes()

    if b"PK\x05\x06" in sig_der:
        raise SystemExit("Generated signature unexpectedly contains EOCD marker")

    sig_start = len(sig_der) + FOOTER_SIZE
    comment = COMMENT_PREFIX + sig_der + struct.pack("<HBBH", sig_start, 0xFF, 0xFF, 0)
    # Fill final comment_size field in footer.
    comment = comment[:-2] + struct.pack("<H", len(comment))
    signed = payload + struct.pack("<H", len(comment)) + comment

    # Self-verify using the exact same byte slices verifier.cpp checks.
    with tempfile.TemporaryDirectory() as td:
        tdp = pathlib.Path(td)
        p = tdp / "p.bin"
        s = tdp / "s.der"
        p.write_bytes(signed[: len(signed) - len(comment) - 2])
        s.write_bytes(signed[len(signed) - sig_start : len(signed) - FOOTER_SIZE])
        subprocess.run(
            [
                "openssl", "cms", "-verify", "-binary", "-inform", "DER",
                "-in", str(s), "-content", str(p),
                "-certfile", str(cert_pem), "-CAfile", str(cert_pem),
                "-noverify", "-purpose", "any", "-out", "/dev/null",
            ],
            check=True,
        )

    out_path.write_bytes(signed)
    print(f"Signed and verified {out_path} ({len(signed)} bytes, comment={len(comment)}, sig={len(sig_der)})")


def main() -> None:
    if len(sys.argv) != 3:
        raise SystemExit(f"Usage: {sys.argv[0]} <unsigned.zip> <signed.zip>")
    root = pathlib.Path(__file__).resolve().parent.parent
    sign_zip(
        pathlib.Path(sys.argv[1]),
        pathlib.Path(sys.argv[2]),
        root / "recovery/keys/argon-ota.pem",
        root / "recovery/keys/argon-ota.x509.pem",
    )


if __name__ == "__main__":
    main()
