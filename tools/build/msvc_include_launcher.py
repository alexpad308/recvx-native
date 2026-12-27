"""Normalize MSVC include diagnostics for Ninja across Windows language packs."""
import subprocess
import sys


def main():
    process = subprocess.Popen(sys.argv[1:], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    prefixes = ["注意: 包含文件:".encode(encoding) for encoding in ("utf-8", "gbk")]
    for line in process.stdout:
        for prefix in prefixes:
            if line.startswith(prefix):
                line = b"Note: including file:" + line[len(prefix):]
                break
        sys.stdout.buffer.write(line)
        sys.stdout.buffer.flush()
    return process.wait()


if __name__ == "__main__":
    sys.exit(main())
