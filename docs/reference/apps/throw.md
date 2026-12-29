# THROW

THROW measures how high you threw the stick, from its time in free fall. Throw
it straight up and catch it. There is nothing to arm or press.

The stick has a glass panel. Catch it over something soft the first few times.

![The THROW screen](../../../site/screens/throw.svg)
![The list of throws](../../../site/screens/throw-list.svg)

## Readings

- The height in metres.
- The time in the air.
- The peak g of the throw and of the catch.
- The best throw of the session.
- A record that survives a restart.

## Buttons

| Press | What it does |
|---|---|
| A click | Clears the session. |
| A hold, twice within four seconds | Clears the record. |
| B click | Lists the last eight throws. `>` marks the best of the session. |

## Limits

- The stick samples at 400 Hz. One second in the air reads 1.23 m.
- The reading assumes you catch the stick at the height you released it. A
  catch 30 cm lower reads about 15 % high on a 1 m throw.
- With a level catch the height is good to about 1 cm.
- A drop is refused. So is a flight shorter than 0.15 s or longer than 3 s.
- A throw that spun faster than 500 °/s is marked, because spin disturbs the
  timing.

## Stored data

THROW keeps the record height and its time in the air.

