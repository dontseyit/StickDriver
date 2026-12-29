# DIVERS

DIVERS is a formation shooter in the style of Galaxian (1979). It is in GAMES
and runs in portrait.

![The DIVERS title screen](../../../site/screens/divers.svg)
![DIVERS in play](../../../site/screens/divers-play.svg)
![DIVERS, game over](../../../site/screens/divers-over.svg)

## Controls

| Input | What it does |
|---|---|
| Tilt | Moves the ship. |
| A click | Starts a game from the title screen, and re-centres the tilt in play. It also resumes from `PAUSED` and plays again at `GAME OVER`. |
| A hold | Pauses. |
| B hold | Returns to the title. |

## Rules

- The gun fires on its own, one bullet at a time. After a miss, the next shot
  waits for the bullet to clear.
- Aliens that dive out of the formation can kill you.
- You have three lives.
- A cyan capsule widens the volley and an amber one raises the firing rate.

## Stored data

DIVERS keeps the best score and its wave, and shows them on the title screen.
