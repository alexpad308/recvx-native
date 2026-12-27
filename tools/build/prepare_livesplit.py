"""Stage the two MSVC SDK files. Pass a local release zip for offline use."""
import argparse
import hashlib
import io
from pathlib import Path
import urllib.request
import zipfile

URL = "https://github.com/LiveSplit/livesplit-core/releases/download/v0.13.0/livesplit-core-v0.13.0-x86_64-pc-windows-msvc.zip"
ROOT = Path(__file__).resolve().parents[2]
WORKSPACE = ROOT.parents[1] if ROOT.parts[-2:] == ("source", "private") else ROOT
SDK = WORKSPACE / "source/sdk/livesplit-core"
FILES = {
    "bindings/livesplit_core.h": "74813a3c93411d8611d64186780a4fbdfe61bcffec2cecb5457636937ba28cd7",
    "livesplit_core.lib": "c3a6e47b854e782d0ef01e6d417141e34061fc4ad822b4bc9ab1b43660d26642",
}


def check(data, digest):
    if hashlib.sha256(data).hexdigest() != digest:
        raise ValueError("LiveSplit v0.13.0 SDK checksum mismatch")
    return data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--zip", type=Path)
    source.add_argument("--download", action="store_true")
    args = parser.parse_args()
    if args.download:
        with urllib.request.urlopen(URL, timeout=60) as stream:
            data = stream.read(8 * 1024 * 1024)
    else:
        data = args.zip.read_bytes()
    check(data, "ec5cbd078afb82f5544e53cf793dad4d5653e2a375310c9ca8193bb12ebf6173")
    with zipfile.ZipFile(io.BytesIO(data)) as package:
        files = [(SDK / Path(k).name, check(package.read(k), v), v) for k, v in FILES.items()]
    SDK.mkdir(parents=True, exist_ok=True)
    for dest, content, digest in files:
        if dest.exists():
            check(dest.read_bytes(), digest)
        else:
            with dest.open("xb") as stream:
                stream.write(content)


if __name__ == "__main__":
    main()
