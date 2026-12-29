# MINES

MINES is a mine-clearing puzzle in the style of Minesweeper. It is in GAMES.

![The MINES setup screen](../../../site/screens/mines.svg)
![A MINES board in play, with three flags](../../../site/screens/mines-board.svg)

## Board

The board is 16 by 8 cells.

| Level | Mines |
|---|---|
| `EASY` | 16 |
| `MEDIUM` (default) | 20 |
| `HARD` | 27 |

The header shows the mines left, the clock and the level. A finished board
shows `BOOM` or `CLEARED`.

## Buttons

| Screen | Press | What it does |
|---|---|---|
| Setup | B click | Selects the level. |
| Setup | A click | Starts a board. |
| Board | A hold, and turn the stick | Moves the cursor. It stays where it is when you release A. |
| Board | A click | Reveals a cell. |
| Board | A click on a number | Reveals its unflagged neighbours, once its flags match the number. |
| Board | B click | Flags a covered cell, or removes the flag. |
| Board | B hold | Returns to the setup screen. |
| Game over | A click | Starts a new board. |

## Rules

- The first press never hits a mine, and it opens a region.
- A press on a number trusts your flags. A wrong flag then sets off a mine, so
  flag with care.
- A flagged cell cannot be revealed.
- A board may need a guess.
- The clock starts on the first reveal and stops at 59:59.
- After a loss every mine shows, the one you hit in red, and a cross marks a
  wrong flag.

## Stored data

MINES keeps the level and the best time of each level. The setup screen shows
the best time.

