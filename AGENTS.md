# AGENTS.md

This file guides coding agents in this repository. StickDriver is firmware for
the M5Stack StickS3, built with PlatformIO on the Arduino framework.

## Read first

- [docs/explanation/architecture.md](docs/explanation/architecture.md): the
  layers, and how apps, capabilities and console pages register.
- [docs/reference/app.md](docs/reference/app.md): the app contract and the
  rules an app follows.
- [docs/tutorials/first-app.md](docs/tutorials/first-app.md): a complete small
  app to start from.
- [docs/reference/theme.md](docs/reference/theme.md): colours and fonts.
- [docs/reference/device.md](docs/reference/device.md): pins, power, battery and
  the board's quirks.

## Commands

```bash
pio test -e native             # host tests for the hardware-free code
pio run -e sticks3             # build the firmware
python3 tools/help_fit.py      # check that each HELP page fits the panel
pio run -e sticks3 -t upload   # flash
pio device monitor             # the serial log, 115200 baud
```

- Run the host tests and the build before you report a change as done.
- Flash only when the user asks.
- Close every serial monitor you open.
- Ask the user to check the screen and the hardware. The host tests cannot see
  them.

## Rules

[docs/reference/app.md](docs/reference/app.md) holds the rules for an app. These
four hold for every change:

- An app is one directory under `src/apps/`. Adding or removing it changes no
  other file.
- An app declares its hardware in `AppInfo::needs`. `ServiceHub` starts and
  stops the peripherals, so call no M5Unified `begin` or power function from an
  app.
- A layer includes only the layers below it, in the order
  [docs/explanation/architecture.md](docs/explanation/architecture.md) draws
  them. `mathx/` includes no Arduino header.
- Logic that the screen cannot prove goes in `mathx/`, with a host test in
  `test/test_<name>/`.

To change a file the base already ships under `src/core/`, `src/ui/`,
`src/services/`, `src/sensors/`, `src/mathx/` or `src/web/`, read
[CONTRIBUTING.md](CONTRIBUTING.md) first.

## Writing style

ALWAYS FOLLOW these rules when writing docs, comments or docstrings in this repo.

### Writing

- Short and precise above all. One exact sentence beats three approximate ones; cut
  every sentence the reader would not miss. As a default, keep paragraphs max 3
  sentences, sentences to 20 words.
- Use infinitives of purpose instead of conditional imperatives.
- Use the generic plural instead of distributive universal quantifiers. Keep "every" when covering all cases is the point.
- Give each sentence one point. Split sentences that chain separate points with "and," "which," or "while."
- Mix short and long sentences. Keep a long sentence when its clauses depend on each other.
- Use verbs instead of nominalizations.
- Use "is," "are," and "has" instead of "serves as," "stands as," "boasts," and "features."
- Cut -ing tags that add interpretation to a fact.
- Vary sentence openings. Don't start consecutive sentences with the same subject.
- Use the active voice when the actor matters. Keep the agentless passive in technical text.
- Join clauses with commas, periods, colons, or parentheses instead of dashes.
- Use one hedge where doubt is real. Never stack hedges ("could potentially").
- Link instead of restating. A rule lives in one place, and everything else points to it.
- Comments does not explain history or justification, only decisions and final verdict.

### Structure

- State the point directly. Use a contrast only when the reader holds the negated view ("It's not X, it's Y" → "It's Y").
- End a paragraph on its last fact. Cut closers that restate it ("That's the real win").
- Replace aphorisms with the specific claim ("At its core," "X is the language of Y").

### Words

- Remove emphasis the sentence doesn't need: intensifiers (really, truly, absolutely), "every single," and ALL CAPS.
- Use plain words instead of AI-favored ones: delve, underscore, showcase, crucial, pivotal, robust (figurative), tapestry, landscape (abstract), intricate, meticulous, vibrant, enhance, additionally.
- Describe things plainly instead of in sales language (nestled, breathtaking, rich heritage, renowned).
- Replace stock figures of speech with the literal claim, unless the writing sample uses them.

### Markdown

Docs are written in GitHub Flavored Markdown.

Docs under `docs/` are sorted into the four Diataxis kinds: `tutorials/`,
`how-to/`, `reference/` and `explanation/`. A page holds one kind.

### Docstrings

- Explain a function's purpose shortly; add detail only where the code doesn't already make it obvious. 
- Follow the simplified Google style already in this repo.
- Document: public functions and classes; non-obvious behaviour or side effects; business logic that needs context.
- Skip: anything already clear from naming and type hints; parameter names/types, return types, obvious behaviour. Document only when the signature isn't clear.
- Cover: the _what_ in natural language; constraints, side effects, and edge cases; the _why_/_how_ when non-obvious.

### Editing existing text

- Keep every fact, name, number, date, quote, and citation. Add none.
- Make each sentence say one clear thing. Fix sentences that contradict each other. If the source contradicts itself, keep both claims and flag the conflict.
- Leave quotations, titles, and proper names unchanged.
- Rewrite a whole paragraph that still sounds generated instead of patching single phrases.
