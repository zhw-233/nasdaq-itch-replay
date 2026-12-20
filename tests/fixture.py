import argparse
from pathlib import Path
from struct import pack

LOCATE = 258
BASE_TIME = 36_000_000_000_000
END = b"\x00\x00"


def frame(body: bytes) -> bytes:
    return pack(">H", len(body)) + body


def message(kind: bytes, tick: int, payload: bytes,
            locate: int = LOCATE) -> bytes:
    timestamp = (BASE_TIME + tick).to_bytes(6, "big")
    header = pack(">cHH", kind, locate, 0) + timestamp
    return frame(header + payload)


def system(code: bytes, tick: int) -> bytes:
    return message(b"S", tick, code, 0)


def directory(tick: int = 2, symbol: bytes = b"TEST",
              locate: int = LOCATE) -> bytes:
    security = pack(">8sccI", symbol.ljust(8), b"Q", b"N", 100)

    flags = b"NCZ TNN1N" + pack(">I", 0) + b"N"

    return message(b"R", tick, security + flags, locate)


def add(tick: int, order_id: int, side: bytes,
        shares: int, price: int, *,
        kind: bytes = b"A",
        symbol: bytes = b"TEST",
        locate: int = LOCATE) -> bytes:
    fields = pack(">QcI8sI",
                  order_id,
                  side,
                  shares,
                  symbol.ljust(8),
                  price)

    if kind == b"F":
        fields += b"NSDQ"

    return message(kind, tick, fields, locate)


def delete(tick: int, order_id: int,
           locate: int = LOCATE) -> bytes:
    return message(b"D", tick, pack(">Q", order_id), locate)


def hand_session() -> list[bytes]:
    return [
        system(b"O", 1),
        directory(),

        add(3, 101, b"B", 100, 1_000_000),
        add(4, 102, b"B", 50, 1_000_000, kind=b"F"),
        add(5, 103, b"B", 80, 999_000),
        add(6, 201, b"S", 70, 1_001_000),

        message(b"E", 7, pack(">QIQ", 101, 40, 7001)),
        message(b"X", 8, pack(">QI", 102, 20)),
        message(b"U", 9, pack(">QQII", 101, 104, 25, 999_500)),

        delete(10, 102),

        message(b"C", 11,
                pack(">QIQcI", 104, 25, 7002, b"Y", 999_400)),

        delete(12, 201),

        system(b"C", 13),

        END,
    ]


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("output", type=Path)
    args = parser.parse_args()

    data = b"".join(hand_session())

    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(data)

    print(len(data))
    print(data[55:60].hex(" "))
