import argparse
import subprocess
from pathlib import Path
from tempfile import TemporaryDirectory

from fixture import hand_session

ROOT = Path(__file__).resolve().parents[1]


def run_replay(binary: Path, source: Path):
    return subprocess.run(
        [str(binary), "--input", str(source), "--symbol", "TEST"],
        capture_output=True,
        timeout=10,
    )


def check_samples(binary: Path, folder: Path):
    expected = (ROOT / "tests" / "expected.csv").read_bytes()

    normal = run_replay(binary, folder / "test.itch")

    if normal.returncode != 0:
        raise SystemExit(
            normal.stderr.decode() or "normal replay failed"
        )

    if normal.stdout != expected:
        raise SystemExit("CSV mismatch")

    summary = (
        b"records=13 order_events=10 bbo_changes=9 "
        b"itch_start=yes itch_end=yes binary_end=yes status=complete\n"
    )

    if normal.stderr != summary:
        raise SystemExit(
            f"unexpected summary: {normal.stderr!r}"
        )

    short = run_replay(binary, folder / "short.itch")

    error = b"record_no=4 byte_offset=93 truncated frame length"

    if short.returncode != 1 or error not in short.stderr:
        raise SystemExit(
            f"unexpected truncation result: {short!r}"
        )

    print("Replay checks passed")


def main():
    parser = argparse.ArgumentParser()

    parser.add_argument(
        "--binary",
        type=Path,
        required=True
    )

    binary = parser.parse_args().binary.resolve()

    folder = ROOT / "out"

    if (folder / "test.itch").is_file() and \
            (folder / "short.itch").is_file():
        check_samples(binary, folder)
        return

    with TemporaryDirectory() as tmp:
        folder = Path(tmp)

        data = b"".join(hand_session())

        (folder / "test.itch").write_bytes(data)
        (folder / "short.itch").write_bytes(data[:94])

        check_samples(binary, folder)


if __name__ == "__main__":
    main()
