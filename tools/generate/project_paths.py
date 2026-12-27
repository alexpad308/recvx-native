"""Single workspace and edition selection for generation and CMake."""
from pathlib import Path
import hashlib
import sys

ROOT = Path(__file__).resolve().parents[2]
_parent = ROOT.parents[1] if len(ROOT.parents) > 1 else ROOT
WORKSPACE = _parent if (ROOT.parts[-2:] == ("source", "private") and
                        (_parent / "CMakePresets.json").is_file()) else ROOT


def extensions_enabled():
    directory = ROOT / "native/extensions"
    manifest = directory / "files.list"
    try:
        listing = manifest.read_text(encoding="utf-8")
        if hashlib.sha256(listing.encode()).hexdigest() != "b3716ffde5b0999fbb9ddd5eb4b12b85032fe1b151f6c917d109425ba63865f1":
            return False
        return all((directory / name).is_file() and (directory / name).stat().st_size
                   for name in listing.splitlines())
    except (OSError, UnicodeError):
        return False


if __name__ == "__main__":
    if sys.argv[1:] != ["--edition"]:
        raise SystemExit("Use --edition")
    print("full" if extensions_enabled() else "public")
