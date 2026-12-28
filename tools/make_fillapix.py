#!/usr/bin/env python3
"""Bakes Fill-a-Pix puzzles into a header.

Run from the project root:

    python3 tools/make_fillapix.py > src/apps/pix/PixPuzzles.h

-------------------------------------------------------------------------------
The puzzles are generated here and not on the device
-------------------------------------------------------------------------------
Making one costs a solver run per clue removed, 162 of them per puzzle. A
laptop runs them in a moment and an S3 would stall, and the result is the same
bytes every time. The device reads a table.

-------------------------------------------------------------------------------
No puzzle needs a guess
-------------------------------------------------------------------------------
The solver below only propagates. It has exactly two rules, it never branches,
and it never assumes. Generation starts from a fully clued board and removes
clues one at a time. It puts a clue back when the solver can no longer finish.

Solvability by pure deduction is therefore the acceptance test every shipped
puzzle passed, and the rules it passed with are the only ones a player needs.

Each puzzle also has exactly one solution. Propagation makes only forced moves,
so a board it solves completely is a board where every cell was forced.
"""
import random
import sys

W, H = 18, 9           # 18 x 13 px = 234 across, 9 x 13 px = 117 down
COUNT = 40
SEED = 20260902

# A picture that is nearly empty or nearly full makes a dull board: almost every
# clue is a 0 or a 9 and the board solves in one pass.
MIN_INK, MAX_INK = 0.28, 0.55

NO_CLUE = 15


def nbhd(c, r):
    """The 3x3 including the cell itself. That is the one difference from
    Minesweeper's neighbourhood, and the reason clues run 0 to 9."""
    return [(c + dc, r + dr)
            for dr in (-1, 0, 1) for dc in (-1, 0, 1)
            if 0 <= c + dc < W and 0 <= r + dr < H]


NBHD = {(c, r): nbhd(c, r) for r in range(H) for c in range(W)}


def picture(rng):
    """A random picture made of blobs. A uniformly random bitmap makes a valid
    puzzle that looks like static. Three rounds of majority smoothing give
    shapes with an inside and an outside."""
    g = [[1 if rng.random() < 0.45 else 0 for _ in range(W)] for _ in range(H)]
    for _ in range(3):
        n = [[0] * W for _ in range(H)]
        for r in range(H):
            for c in range(W):
                s = sum(g[y][x] for x, y in NBHD[(c, r)])
                n[r][c] = 1 if s * 2 > len(NBHD[(c, r)]) else 0
        g = n
    return g


def solve(clues):
    """Propagation only. Returns the completed grid, or None if it stalls.

    Two rules, and no third:
      - the shaded already found equal the clue  -> the rest of the 3x3 is empty
      - shaded plus unknowns equal the clue      -> the rest of the 3x3 is shaded
    """
    UNK = -1
    cell = [[UNK] * W for _ in range(H)]
    while True:
        moved = False
        for (c, r), k in clues.items():
            N = NBHD[(c, r)]
            s = sum(1 for x, y in N if cell[y][x] == 1)
            u = [(x, y) for x, y in N if cell[y][x] == UNK]
            if not u:
                continue
            if s == k:
                for x, y in u:
                    cell[y][x] = 0
                moved = True
            elif s + len(u) == k:
                for x, y in u:
                    cell[y][x] = 1
                moved = True
        if not moved:
            break
    if any(cell[r][c] == UNK for r in range(H) for c in range(W)):
        return None
    return cell


def make(rng):
    pic = picture(rng)
    ink = sum(sum(row) for row in pic) / float(W * H)
    if not (MIN_INK <= ink <= MAX_INK):
        return None

    full = {(c, r): sum(pic[y][x] for x, y in NBHD[(c, r)])
            for r in range(H) for c in range(W)}
    if solve(full) != pic:
        return None

    # Greedy, in a random order, so the surviving clues are not a pattern.
    order = list(full)
    rng.shuffle(order)
    clues = dict(full)
    for key in order:
        k = clues.pop(key)
        if solve(clues) != pic:
            clues[key] = k
    return pic, clues


def main():
    rng = random.Random(SEED)
    puzzles, rejected = [], 0
    while len(puzzles) < COUNT:
        m = make(rng)
        if m is None:
            rejected += 1
            continue
        puzzles.append(m)

    kept = sorted(len(c) for _, c in puzzles)
    out = sys.stdout
    out.write("#pragma once\n")
    out.write("// " + "-" * 77 + "\n")
    out.write("//  Fill-a-Pix puzzles. GENERATED, do not edit.\n")
    out.write("//\n")
    out.write("//    python3 tools/make_fillapix.py > src/apps/pix/PixPuzzles.h\n")
    out.write("//\n")
    out.write("//  Each puzzle was accepted only when a solver that never guesses finished\n")
    out.write("//  it. See the header of the tool. Each therefore has exactly one solution:\n")
    out.write("//  propagation makes only forced moves, so a board it completes is a board\n")
    out.write("//  where every cell was forced.\n")
    out.write("//\n")
    out.write("//  %d puzzles, seed %d, %d pictures rejected as too empty or too full.\n"
              % (COUNT, SEED, rejected))
    out.write("//  Clues kept: %d to %d of %d cells (median %d, %d%%).\n"
              % (kept[0], kept[-1], W * H, kept[len(kept) // 2],
                 round(100.0 * kept[len(kept) // 2] / (W * H))))
    out.write("// " + "-" * 77 + "\n")
    out.write("#include <cstdint>\n\nnamespace sd {\n\n")
    out.write("constexpr int     kPixCols   = %d;\n" % W)
    out.write("constexpr int     kPixRows   = %d;\n" % H)
    out.write("constexpr int     kPixCells  = kPixCols * kPixRows;\n")
    out.write("constexpr uint8_t kPixNoClue = %d;\n" % NO_CLUE)
    out.write("constexpr int     kPixCount  = %d;\n\n" % COUNT)
    out.write("/// One byte per cell in row order, kPixNoClue where there is no clue.\n")
    out.write("inline constexpr uint8_t kPixClues[kPixCount][kPixCells] = {\n")
    for i, (pic, clues) in enumerate(puzzles):
        out.write("    {  // %d: %d clues, %d shaded\n"
                  % (i, len(clues), sum(sum(row) for row in pic)))
        for r in range(H):
            row = ["%2d" % clues.get((c, r), NO_CLUE) for c in range(W)]
            out.write("        " + ",".join(row) + ("," if r < H - 1 else "") + "\n")
        out.write("    },\n")
    out.write("};\n\n}  // namespace sd\n")

    sys.stderr.write("%d puzzles, %d rejected; clues %d-%d (median %d)\n"
                     % (COUNT, rejected, kept[0], kept[-1], kept[len(kept) // 2]))


if __name__ == "__main__":
    main()
