from __future__ import annotations

import argparse
import random
import re
import statistics
import subprocess
import sys
import time
from pathlib import Path
from struct import pack

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests"))
import fixture as fx  # noqa: E402

BID_LOW, BID_HIGH = 999_980, 999_999
ASK_LOW, ASK_HIGH = 1_000_001, 1_000_020
DAY_NS = 86_400_000_000_000
RECORDS_RE = re.compile(r"\brecords=(\d+)\b")


def clamp_price(side: bytes, price: int) -> int:
    if side == b"B":
        return max(BID_LOW, min(BID_HIGH, price))
    return max(ASK_LOW, min(ASK_HIGH, price))


def validate_symbol(symbol: str) -> bytes:
    try:
        raw = symbol.encode("ascii")
    except UnicodeEncodeError as exc:
        raise SystemExit(f"--symbol must be ASCII: {symbol!r}") from exc
    if not (1 <= len(raw) <= 8) or symbol.startswith("--") or symbol == "-h":
        raise SystemExit("--symbol must be 1-8 ASCII bytes (and not '-h' or '--*')")
    if symbol.rstrip(" ") != symbol:
        raise SystemExit("--symbol must not contain trailing spaces")
    return raw


def generate(path: Path, count: int, seed: int, symbol: bytes) -> None:
    if fx.BASE_TIME + count + 3 >= DAY_NS:
        raise SystemExit("--count exceeds single trading day nanosecond timestamp range")

    rng = random.Random(seed)
    active: list[list] = []  # [order_id, side, price, shares]
    next_id = 1 << 54
    path.parent.mkdir(parents=True, exist_ok=True)

    with path.open("wb") as f:
        f.write(fx.system(b"O", 1))
        f.write(fx.directory(symbol=symbol))
        for tick in range(3, count + 3):
            # 维持活跃订单数不高于 5,000（建簿热身后稳定在 500～5,000，分布偏向上限）
            if not active or len(active) <= 500:
                kind = rng.choice("AF")
            elif len(active) >= 5000:
                kind = rng.choice("EECXXDDU")
            else:
                kind = rng.choice("AAFEECXXDDUU")

            if kind in "AF":
                next_id += 1
                side = rng.choice((b"B", b"S"))
                price = (
                    rng.randint(BID_LOW, BID_HIGH)
                    if side == b"B"
                    else rng.randint(ASK_LOW, ASK_HIGH)
                )
                size = rng.randint(1, 500)
                f.write(
                    fx.add(
                        tick, next_id, side, size, price,
                        kind=kind.encode(), symbol=symbol,
                    )
                )
                active.append([next_id, side, price, size])
            else:
                idx = rng.randrange(len(active))
                oid, side, price, size = active[idx]
                if kind == "U":
                    next_id += 1
                    price = clamp_price(side, price + rng.randint(-1, 1))
                    size = rng.randint(1, 500)
                    f.write(fx.message(b"U", tick, pack(">QQII", oid, next_id, size, price)))
                    active[idx] = [next_id, side, price, size]
                elif kind == "D":
                    f.write(fx.delete(tick, oid))
                    active[idx] = active[-1]
                    active.pop()
                else:
                    qty = rng.randint(1, size)
                    if kind == "X" and qty == size:
                        # ITCH 5.0 规范：X 为部分撤单，全量撤销改用 D
                        f.write(fx.delete(tick, oid))
                    else:
                        payload = pack(">QI", oid, qty)
                        if kind in "EC":
                            payload += pack(">Q", tick)
                        if kind == "C":
                            exec_price = price - 2 if side == b"B" else price + 2
                            payload += pack(">cI", b"Y", exec_price)
                        f.write(fx.message(kind.encode(), tick, payload))
                    if qty == size:
                        active[idx] = active[-1]
                        active.pop()
                    else:
                        active[idx][3] = size - qty

        f.write(fx.system(b"C", count + 3))
        f.write(fx.END)


def run_once(binary: Path, sample: Path, symbol: str, summary_only: bool) -> tuple[float, str]:
    cmd = [str(binary), "--input", str(sample), "--symbol", symbol]
    if summary_only:
        cmd.append("--summary-only")
    t0 = time.perf_counter()
    res = subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    dt = time.perf_counter() - t0
    diag = res.stderr.decode(errors="replace").strip()
    if res.returncode != 0:
        raise SystemExit(
            f"replay failed (exit={res.returncode}) for {' '.join(cmd)}: {diag}"
        )
    if "status=complete" not in diag.split():
        raise SystemExit(f"unexpected replay status: {diag!r}")
    return dt, diag


def parse_records(diag: str) -> int:
    match = RECORDS_RE.search(diag)
    if not match or int(match.group(1)) <= 0:
        raise SystemExit(f"cannot parse records count from summary: {diag!r}")
    return int(match.group(1))


def bench_mode(label: str, binary: Path, sample: Path, symbol: str,
               runs: int, summary_only: bool) -> str:
    # 预热 1 次，确保样本进入操作系统 Page Cache，减少冷读抖动
    _, expected_diag = run_once(binary, sample, symbol, summary_only)
    total_records = parse_records(expected_diag)
    times: list[float] = []
    for _ in range(runs):
        dt, diag = run_once(binary, sample, symbol, summary_only)
        if diag != expected_diag:
            raise SystemExit(
                f"{label}: summary mismatch across runs: {diag!r} != {expected_diag!r}"
            )
        times.append(dt)
    med = statistics.median(times)
    mps = total_records / med / 1e6
    ns_per_msg = med * 1e9 / total_records
    print(f"[{label}] median={med:.4f}s (runs={[round(t, 4) for t in times]})")
    print(f"  throughput={mps:.2f} M records/s | amortized={ns_per_msg:.1f} ns/record")
    print(f"  summary: {expected_diag}")
    return expected_diag


def main() -> None:
    p = argparse.ArgumentParser()
    p.add_argument("--binary", type=Path, default=ROOT / "build/release/itch-replay")
    p.add_argument("--sample", type=Path, default=None)
    p.add_argument("--symbol", default="TEST")
    p.add_argument("--count", type=int, default=1_000_000)
    p.add_argument("--seed", type=int, default=20261230)
    p.add_argument("--runs", type=int, default=5)
    p.add_argument("--regenerate", action="store_true", help="Force regenerating the sample file")
    args = p.parse_args()

    symbol_bytes = validate_symbol(args.symbol)
    if args.count < 1:
        raise SystemExit("--count must be >= 1")
    if args.runs < 1:
        raise SystemExit("--runs must be >= 1")
    if not args.binary.exists():
        raise SystemExit(f"binary not found: {args.binary}")

    if args.sample is None:
        sample = ROOT / "out" / f"bench_{symbol_bytes.hex()}_{args.count}_{args.seed}.itch"
    else:
        sample = args.sample

    if args.regenerate or not sample.exists():
        print(f"Generating {args.count:,} events ({args.symbol}) -> {sample} ...")
        generate(sample, args.count, args.seed, symbol_bytes)
    else:
        print(f"Reusing existing sample (pass --regenerate to rebuild): {sample}")

    size_mb = sample.stat().st_size / (1024 * 1024)
    print(f"Sample: {sample} ({size_mb:.2f} MiB)")

    summary_diag = bench_mode("summary-only (decode + book)", args.binary, sample,
                              args.symbol, args.runs, summary_only=True)
    csv_diag = bench_mode("full CSV (-> DEVNULL)", args.binary, sample,
                          args.symbol, args.runs, summary_only=False)
    if summary_diag != csv_diag:
        raise SystemExit(f"mode summary mismatch: {summary_diag!r} != {csv_diag!r}")


if __name__ == "__main__":
    main()
