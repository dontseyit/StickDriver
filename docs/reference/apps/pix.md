# PIX

PIX holds 40 logic puzzles in the style of Fill-a-Pix. It is in GAMES.

![The PIX list screen](../../../site/screens/pix.svg)
![A PIX board half solved, with one clue red](../../../site/screens/pix-board.svg)

A clue counts the shaded cells in the 3×3 around it, its own cell included. The
shaded cells form an abstract shape.

## Board

The board is 18 by 9 cells, and a clue reads 0 to 9. The header shows the clues
met out of the total, the clock and `SOLVED`.

## Buttons

| Screen | Press | What it does |
|---|---|---|
| List | B click | Selects the next puzzle. |
| List | A click | Opens the puzzle. A solved puzzle starts over. |
| List | A hold | Jumps to the next unsolved puzzle. |
| Board | A hold, and turn the stick | Moves the cursor, as in [MINES](mines.md). |
| Board | A click | Shades a cell. A second press removes the mark. |
| Board | B click | Rules a cell out. A second press removes the mark. |
| Board | B hold | Returns to the list. |

## Rules

- No puzzle needs a guess.
- A puzzle is solved when every clue is met. Ruling cells out is optional.
- A met clue dims. A clue turns red when it can no longer come out right:
  remove the wrong mark and go on.
- A solved board takes no marks.

## Stored data

PIX keeps the list of solved puzzles, the selected puzzle, and the marks and
the clock of the last puzzle you opened. It drops them when a firmware update
changes the puzzle set.

