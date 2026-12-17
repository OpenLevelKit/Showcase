"""Public names shared by the local packager and the GitHub draft check."""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
VERSION = "0.2.0-wasm.1"
ARCHIVE = f"Pinewater-{VERSION}-Shipping.zip"
RECEIPT = f"Pinewater-{VERSION}-SHA256.txt"


def checksum_record(digest):
    if not re.fullmatch("[a-f0-9]{64}", digest):
        raise ValueError("Invalid archive digest")
    return f"{digest}  {ARCHIVE}\n".encode("ascii")
