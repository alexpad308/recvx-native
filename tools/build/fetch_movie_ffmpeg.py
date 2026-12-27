"""Restore the hash-pinned local movie SDK; no configure-time downloads."""
import hashlib
import json
from pathlib import Path
import urllib.request
import zipfile

ROOT = Path(__file__).resolve().parents[2]
import sys
sys.path.insert(0, str(ROOT / "tools/generate"))
from project_paths import WORKSPACE


def main():
    manifest = ROOT / "deps/manifests/movie_ffmpeg_recovery.json"
    receipt = json.loads(manifest.read_text(encoding="utf-8-sig"))
    packages = json.loads((ROOT / "deps/manifests/runtime-packages.json").read_text(encoding="utf-8-sig"))
    registered = [row for row in packages["packages"] if row["root"] == "source/sdk/ffmpeg"]
    if len(registered) != 1:
        raise ValueError("Expected one registered movie decoder SDK")
    cache = WORKSPACE / "source/build/cache/movie_ffmpeg"
    cache.mkdir(parents=True, exist_ok=True)
    archive = cache / receipt["asset_name"]

    def matches(path):
        return (path.is_file() and path.stat().st_size == receipt["asset_bytes"]
                and hashlib.sha256(path.read_bytes()).hexdigest() == receipt["sha256"])

    if not matches(archive):
        request = urllib.request.Request(receipt["download_url"],
                                         headers={"User-Agent": "recvx-sdk-fetch"})
        with urllib.request.urlopen(request, timeout=90) as response:
            data = response.read()
        if (len(data) != receipt["asset_bytes"]
                or hashlib.sha256(data).hexdigest() != receipt["sha256"]):
            raise ValueError("Movie FFmpeg archive size/hash mismatch")
        archive.write_bytes(data)

    directory = WORKSPACE / "source/sdk/ffmpeg"
    directory.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(archive) as sdk:
        for item in registered[0]["files"]:
            relative = item["path"]
            target = (directory / relative).resolve()
            if not target.is_relative_to(directory.resolve()):
                raise ValueError(f"Unexpected SDK destination: {relative}")
            if relative == "recvx-sdk-receipt.json":
                text = json.dumps(receipt, indent=2) + "\n"
                candidates = (text.encode("utf-8"), text.replace("\n", "\r\n").encode("utf-8"))
                data = next((candidate for candidate in candidates
                             if hashlib.sha256(candidate).hexdigest() == item["sha256"]), b"")
            else:
                data = sdk.read(archive.stem + "/" + relative)
            if len(data) != item["bytes"] or hashlib.sha256(data).hexdigest() != item["sha256"]:
                raise ValueError(f"Registered movie SDK file differs: {relative}")
            if target.exists() and target.read_bytes() != data:
                raise ValueError(f"Refusing to overwrite a modified SDK file: {relative}")
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
    for component in ("avcodec", "avformat", "avutil", "swscale"):
        for relative in (f"include/lib{component}/{component}.h", f"lib/{component}.lib"):
            if not (directory / relative).is_file():
                raise ValueError(f"Missing movie SDK file: {relative}")
    for component, version in receipt["libraries"].items():
        name = f"{component}-{version.split('.')[0]}"
        if not (directory / "bin" / f"{name}.dll").is_file():
            raise ValueError(f"Missing movie SDK DLL: {name}")
    print("Movie SDK restored. Configure with:")
    print(f'cmake --preset native_x64 -DRECVX_MOVIE_FFMPEG_ROOT="{directory.as_posix()}"')


if __name__ == "__main__":
    main()
