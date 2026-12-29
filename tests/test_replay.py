from __future__ import annotations

import argparse
import random
import subprocess
from itertools import zip_longest
from pathlib import Path
from struct import pack
from tempfile import TemporaryDirectory

import fixture as fx

ROOT = Path(__file__).resolve().parents[1]
HEADER = "record_no,timestamp_ns,bid_price,bid_size,ask_price,ask_size\n"

WITHOUT_FIFTH = HEADER + """3,36000000000003,100.0000,100,,
4,36000000000004,100.0000,150,,
5,36000000000006,100.0000,150,100.1000,70
6,36000000000007,100.0000,110,100.1000,70
7,36000000000008,100.0000,90,100.1000,70
8,36000000000009,100.0000,30,100.1000,70
9,36000000000010,99.9500,25,100.1000,70
10,36000000000011,,,100.1000,70
11,36000000000012,,,,
"""


def summary(records: int, events: int, changes: int) -> str:
    return (
        f"records={records} order_events={events} bbo_changes={changes} "
        "itch_start=yes itch_end=yes binary_end=yes status=complete\n"
    )


def verify(
    binary: Path,
    path: Path,
    label: str,
    data: bytes,
    code: int,
    diagnostic: str,
    expected: str | None = None,
) -> None:
    path.write_bytes(data)
    result = subprocess.run(
        [str(binary), "--input", str(path), "--symbol", "TEST"],
        capture_output=True,
        timeout=30,
    )
    log = result.stderr.decode()
    if result.returncode != code or diagnostic not in log:
        raise SystemExit(
            f"{label}: expected exit={code} with {diagnostic!r}, "
            f"got exit={result.returncode} stderr={log!r}"
        )
    if expected is not None:
        if log != diagnostic:
            raise SystemExit(f"{label}: summary mismatch: {log!r}")
        if result.stdout != expected.encode():
            pairs = zip_longest(
                expected.splitlines(True),
                result.stdout.decode().splitlines(True),
            )
            for line_no, (want, got) in enumerate(pairs, 1):
                if want != got:
                    raise SystemExit(
                        f"{label}: CSV mismatch at line {line_no}: "
                        f"expected {want!r}, got {got!r}"
                    )


def edge_cases() -> list[tuple]:
    session = fx.hand_session()
    data = b"".join(session)
    start, directory, first = session[:3]
    prefix = start + directory
    tail = session[-2] + fx.END

    bad_side = first[:21] + b"!" + first[22:]
    bad_delete = data[:306] + b"\x00\x14" + data[308:327] + b"\0" + data[327:]
    replace_same = fx.message(b"U", 4, pack(">QQII", 101, 104, 100, 1_000_000))
    too_many = fx.message(b"X", 4, pack(">QI", 101, 101))
    large_id = (1 << 60) + 1
    wide = (
        fx.add(3, 1, b"S", 10, 3002)
        + fx.add(4, large_id, b"S", 30, 3002)
        + fx.delete(5, large_id)
        + fx.delete(6, 1)
    )
    other_locate = fx.add(3, 5, b"!", 20, 1, locate=259)
    unknown_type = fx.message(b"?", 7, b"", locate=777)
    reuse_id = fx.delete(4, 101) + fx.add(5, 101, b"B", 100, 1_000_000)

    return [
        (data[:-2], 0, "binary_end=no status=incomplete"),
        (data[:-1], 1, "record_no=14 byte_offset=400 truncated frame length"),
        (data[:94], 1, "record_no=4 byte_offset=93 truncated frame length"),
        (data[:95], 1, "record_no=4 byte_offset=93 truncated or unreadable frame body"),
        (bad_delete, 1, "record_no=10 byte_offset=306 invalid length for D: expected 19, got 20"),
        (data + b"!", 1, "record_no=14 byte_offset=400 data after BinaryFILE end"),
        (data[:-2] + first + fx.END, 1, "message after ITCH end of messages"),
        (start + first + tail, 1, "symbol not found: TEST"),
        (prefix + fx.directory(locate=259) + tail, 1, "conflicting stock locate for symbol"),
        (prefix + bad_side + tail, 1, "invalid buy/sell indicator"),
        (prefix + other_locate + tail, 0, summary(4, 0, 0)),
        (prefix + unknown_type + tail, 1, "unknown ITCH message type (byte 63)"),
        (prefix + first + first + tail, 1, "duplicate active order ID 101"),
        (prefix + fx.delete(4, 100) + tail, 1, "unknown order ID 100"),
        (prefix + fx.add(3, 50, b"B", 0, 1) + tail, 1, "zero shares for order ID 50"),
        (prefix + first + too_many + tail, 1, "invalid reduction for order ID 101"),
        (data[len(start):], 0, "itch_start=no itch_end=yes binary_end=yes status=incomplete"),
        (start + first + directory + tail, 0, summary(4, 0, 0)),
        (prefix + first + replace_same + fx.delete(5, 104) + tail, 0, summary(6, 3, 2)),
        (b"".join(session[:4] + session[5:]), 0, summary(12, 9, 9), WITHOUT_FIFTH),
        (prefix + first + reuse_id + tail, 0, summary(6, 3, 3)),
        (prefix + wide + tail, 0, summary(7, 4, 4)),
    ]


def check_cli(binary: Path, path: Path, expected_csv: bytes) -> None:
    data = b"".join(fx.hand_session())
    path.write_bytes(data)

    file_args = ["--input", str(path), "--symbol", "TEST"]
    pipe_args = ["--input", "-", "--symbol", "TEST"]
    usage = b"Usage: itch-replay --input FILE|- --symbol SYMBOL [--summary-only]\n"
    full = summary(13, 10, 9).encode()

    custom = b"".join([
        fx.system(b"O", 1),
        fx.directory(symbol=b"EIGHT123", locate=300),
        fx.add(3, 101, b"B", 100, 1_000_000),
        fx.add(4, 101, b"S", 7, 1_000_007, symbol=b"EIGHT123", locate=300),
        fx.system(b"C", 5),
        fx.END,
    ])
    custom_args = ["--symbol", "EIGHT123", "--input", "-"]
    custom_csv = (HEADER + "4,36000000000004,,,100.0007,7\n").encode()

    checks = [
        (["--help"], b"", usage, b""),
        (["-h"], b"", usage, b""),
        (pipe_args, data, expected_csv, full),
        (file_args + ["--summary-only"], b"", b"", full),
        (["--summary-only"] + pipe_args, data, b"", full),
        (custom_args, custom, custom_csv, summary(5, 1, 1).encode()),
        (["--symbol", "OLD"] + file_args, b"", expected_csv, full),
        (
            pipe_args,
            data[:-2],
            expected_csv,
            full.replace(
                b"binary_end=yes status=complete",
                b"binary_end=no status=incomplete",
            ),
        ),
    ]
    for args, stdin, out, err in checks:
        got = subprocess.run(
            [str(binary), *args],
            input=stdin,
            capture_output=True,
            timeout=10,
        )
        if (got.returncode, got.stdout, got.stderr) != (0, out, err):
            raise SystemExit(f"CLI check failed for {args!r}: {got!r}")

    required = b"--input and a 1-8 byte --symbol are required"
    missing = ["--input", "-", "--symbol", "MISSING"]
    errors = [
        ([], required, True, b""),
        (["--other"], b"unknown argument: --other", True, b""),
        (["--symbol"], b"missing value for --symbol", True, b""),
        (["--input", "--symbol", "TEST"], b"missing value for --input", True, b""),
        (["--symbol", "-h"], b"missing value for --symbol", True, b""),
        (["--input", "-", "--symbol", "123456789"], required, True, b""),
        (["--input", str(path) + ".absent", "--symbol", "TEST"], b"cannot open path", False, b""),
        (missing, b"symbol not found: MISSING", False, HEADER.encode()),
        (missing + ["--summary-only"], b"symbol not found: MISSING", False, b""),
    ]
    for args, reason, show_usage, out in errors:
        got = subprocess.run(
            [str(binary), *args],
            input=data,
            capture_output=True,
            timeout=10,
        )
        if (
            got.returncode != 1
            or got.stdout != out
            or reason not in got.stderr
            or got.stderr.endswith(usage) != show_usage
        ):
            raise SystemExit(f"CLI error check failed for {args!r}: {got!r}")


def reference_quote(orders: dict[int, tuple[bytes, int, int]], side: bytes, choose_price) -> str:
    prices = [(price, qty) for s, price, qty in orders.values() if s == side]
    if not prices:
        return ","
    best = choose_price(price for price, _ in prices)
    total = sum(qty for price, qty in prices if price == best)
    return f"{best // 10000}.{best % 10000:04},{total}"


def differential(count: int, seed: int) -> tuple[bytes, str, str]:
    rng = random.Random(seed)
    orders: dict[int, tuple[bytes, int, int]] = {}
    previous = ",,,"
    rows = [HEADER]
    frames = [fx.system(b"O", 1), fx.directory()]
    next_id = 1 << 54

    for tick in range(3, count + 3):
        kind = rng.choice("AAFEECXXDDUU" if orders else "AF")
        if kind in "AF":
            next_id += 1
            side = rng.choice([b"B", b"S"])
            prices = range(999900, 1000000) if side == b"B" else range(1000001, 1000101)
            price = rng.choice(prices)
            size = rng.randint(1, 500)
            frames.append(fx.add(tick, next_id, side, size, price, kind=kind.encode()))
            orders[next_id] = (side, price, size)
        else:
            oid = rng.choice(tuple(orders))
            side, price, size = orders.pop(oid)
            if kind == "U":
                next_id += 1
                price += rng.randint(-1, 1)
                size = rng.randint(1, 500)
                payload = pack(">QQII", oid, next_id, size, price)
                orders[next_id] = (side, price, size)
            elif kind == "D":
                payload = pack(">Q", oid)
            else:
                quantity = rng.randint(1, size)
                payload = pack(">QI", oid, quantity)
                if kind in "EC":
                    payload += pack(">Q", tick)
                if kind == "C":
                    payload += pack(">cI", b"Y", price + 2)
                if size > quantity:
                    orders[oid] = (side, price, size - quantity)
            frames.append(fx.message(kind.encode(), tick, payload))

        current = (
            reference_quote(orders, b"B", max)
            + ","
            + reference_quote(orders, b"S", min)
        )
        if previous != current:
            rows.append(f"{tick},{fx.BASE_TIME + tick},{current}\n")
            previous = current

    frames.extend([fx.system(b"C", count + 3), fx.END])
    return b"".join(frames), "".join(rows), summary(count + 3, count, len(rows) - 1)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--binary", type=Path, required=True)
    parser.add_argument("--seed", type=int, default=259)
    parser.add_argument("--events", type=int, default=10_000)
    args = parser.parse_args()

    binary = args.binary.resolve(strict=True)
    expected_bytes = (ROOT / "tests" / "expected.csv").read_bytes()
    expected_text = expected_bytes.decode()

    with TemporaryDirectory() as tmp:
        sample = Path(tmp) / "sample.itch"

        check_cli(binary, sample, expected_bytes)
        verify(
            binary,
            sample,
            "hand-session",
            b"".join(fx.hand_session()),
            0,
            summary(13, 10, 9),
            expected_text,
        )

        for idx, case in enumerate(edge_cases(), 1):
            verify(binary, sample, f"edge-{idx}", *case)

        diff_data, diff_csv, diff_summary = differential(args.events, args.seed)
        verify(binary, sample, "differential", diff_data, 0, diff_summary, diff_csv)

    print("Replay CLI, edge-case, and differential checks passed")


if __name__ == "__main__":
    main()
