"""Pure-Python port of gol's pattern parsers (parse.c), used for the launcher preview.

Cells are (x, y) tuples in grid coordinates, exactly as the game places them.
"""

import re

SIZE = 256
CENTER = SIZE // 2

_PAIR = r"([+-]?\d+)(?:\s+|(?=[+-]))([+-]?\d+)"
_RLE_HEADER = re.compile(r"x\s*=\s*([+-]?\d+),\s*y\s*=\s*([+-]?\d+)", re.ASCII)
_LIFE105_BLOCK = re.compile(r"#P\s*" + _PAIR, re.ASCII)
_LIFE106_CELL = re.compile(r"\s*" + _PAIR, re.ASCII)


class PatternError(ValueError):
    pass


def _alive(cells, x, y):
    if 0 <= x < SIZE and 0 <= y < SIZE:
        cells.add((x, y))
    else:
        raise PatternError("pattern does not fit into the grid")


def _check_offset(a, b):
    if abs(a) > SIZE or abs(b) > SIZE:
        raise PatternError("coordinates exceed the grid size")


def _half(n):
    """Integer division by two, truncating toward zero like C."""
    return n // 2 if n >= 0 else -((-n) // 2)


def _detect_format(lines):
    for line in lines:
        if line.startswith("#Life 1.06"):
            return "life106"
        if line.startswith("#Life 1.05"):
            return "life105"
        if _RLE_HEADER.match(line):
            return "rle"
        if line[:1] in ("#", "!", "\r", "\n"):
            continue
        if "$" in line or "!" in line:
            return "rle"
        if line[0] in "0123456789+-":
            return "life106"
        break
    return "plaintext"


def _parse_rle(lines):
    cells = set()
    x0 = y0 = CENTER
    x, y = x0, y0
    count = 0

    for line in lines:
        if line.startswith("#"):
            continue

        header = _RLE_HEADER.match(line)
        if header:
            x0 = CENTER - _half(int(header[1]))
            y0 = CENTER - _half(int(header[2]))
            x, y = x0, y0
            continue

        for ch in line:
            c = ch.upper() if ch.isascii() else ch

            if "0" <= c <= "9":
                count = count * 10 + int(c)
                if count > SIZE:
                    raise PatternError("run length exceeds the grid size")
            elif "A" <= c <= "Z":
                for _ in range(count or 1):
                    if c != "B":
                        _alive(cells, x, y)
                    x += 1
                count = 0
            elif c == "$":
                x = x0
                y += count or 1
                count = 0
            elif c == "!":
                return cells

    return cells


def _parse_plaintext(lines):
    rows = [line for line in lines if line[:1] not in ("!", "#")]
    width = height = 0

    for row, line in enumerate(rows):
        length = len(re.split(r"[\r\n]", line, maxsplit=1)[0])
        if length > 0:
            height = row + 1
            width = max(width, length)

    cells = set()
    x0 = CENTER - width // 2
    y = CENTER - height // 2

    for line in rows:
        x = x0
        for ch in line:
            if ch in "Oo*":
                _alive(cells, x, y)
            x += 1
        y += 1

    return cells


def _parse_life105(lines):
    cells = set()
    x0 = y = CENTER

    for line in lines:
        if line.startswith("#"):
            block = _LIFE105_BLOCK.match(line)
            if block:
                bx, by = int(block[1]), int(block[2])
                _check_offset(bx, by)
                x0 = CENTER + bx
                y = CENTER + by
            continue

        x = x0
        for ch in line:
            if ch == "*":
                _alive(cells, x, y)
            x += 1
        y += 1

    return cells


def _parse_life106(lines):
    cells = set()

    for line in lines:
        if line.startswith("#"):
            continue

        pair = _LIFE106_CELL.match(line)
        if pair:
            x, y = int(pair[1]), int(pair[2])
            _check_offset(x, y)
            _alive(cells, CENTER + x, CENTER + y)

    return cells


_PARSERS = {
    "rle": _parse_rle,
    "plaintext": _parse_plaintext,
    "life105": _parse_life105,
    "life106": _parse_life106,
}


def parse_pattern(data):
    """Parse pattern text; raises PatternError just like the game's parser fails."""
    lines = re.findall(r"[^\n]*\n|[^\n]+", data)
    cells = _PARSERS[_detect_format(lines)](lines)

    if not cells:
        raise PatternError("no live cells found")

    return cells


def load_pattern(path):
    with open(path, "rb") as f:
        return parse_pattern(f.read().decode("latin-1"))


def write_life106(cells, path):
    """Write cells in Life 1.06 format, which the game places relative to the center."""
    with open(path, "w") as f:
        f.write("#Life 1.06\n")
        for x, y in sorted(cells):
            f.write(f"{x - CENTER} {y - CENTER}\n")
