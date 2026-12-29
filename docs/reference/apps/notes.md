# NOTES

NOTES shows the notes the stick holds. You write them on a phone, through
[CONSOLE](console.md). Reading them needs no network.

![The list of notes](../../../site/screens/notes.svg)
![A note](../../../site/screens/notes-read.svg)
![A note filling the panel](../../../site/screens/notes-big.svg)

## Screens

| Screen | What it shows |
|---|---|
| List | The notes, newest first. A row shows the title and the size in bytes. |
| Note | The text, in pages. A badge counts the pages. |
| Big | The text in the largest of three sizes that fits the panel. |

## Buttons

| Screen | Press | What it does |
|---|---|---|
| List | B click | Moves to the next note. |
| List | A hold | Moves back one note. |
| List | A click | Opens the note. |
| Note | B click | Scrolls. |
| Note | A click | Opens the big view. |
| Note | A hold | Returns to the list. |
| Big | Any button | Returns to the note. |

## What is kept from the text

The title is the first line that is not blank, cut to 26 bytes.

The panel draws ASCII and the Turkish letters. On save, the stick changes the
text once:

- every other character becomes `?`;
- tabs become spaces, and control characters are dropped;
- trailing spaces and blank lines at either end are trimmed.

## Limits

- The stick holds up to 64 notes of 2048 bytes each.
- The first time NOTES opens, it shows `preparing storage` for a few seconds.

## Stored data

Each note is a file on the stick's 1.5 MB storage partition. Notes survive a
restart, and an update that does not erase the device.

[How to write a note](../../how-to/write-a-note.md) gives the steps.

