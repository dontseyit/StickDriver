# How to develop with an agent

StickDriver was built with a coding agent, and the repository is set up so the
next one stays consistent. A new session, or a different model, picks up the
project's conventions from its first message instead of guessing them.

## What the repository carries

| File | What it does |
|---|---|
| [AGENTS.md](../../AGENTS.md) | The instructions an agent reads when a session starts: the docs to read, the commands, the rules and the writing style. |
| `.claude/skills/new-app/SKILL.md` | A Claude Code skill with the steps for adding an app. |
| [App reference](../reference/app.md) | The app contract and the rules. |
| [Architecture](../explanation/architecture.md) | The layers and the reasons behind them. |

Agents that follow the AGENTS.md convention read that file on their own. Claude
Code reads it when the repository has no `CLAUDE.md`, and it finds the skill
without any setting.

## Run a session

1. Start from the `sandbox` branch to build your own tools. It holds the
   framework and the base apps.
2. Describe the app you want. In Claude Code, `/new-app` starts the skill.
3. Let the agent write the app, run the host tests and build the firmware.
4. Flash the build and check it on the stick. The agent cannot see the screen
   or feel the buttons, so that check is yours.
5. Tell the agent what you saw. Repeat from step 3.

## Know what the tests cover

`pio test -e native` runs on your computer. It covers `mathx/` and three
hardware-free files: the capability rules, the launcher's app order and the
console's URL lookup.

No host test covers a screen or a peripheral. Put the logic you want tested in
`mathx/`, and keep the check on the stick for the rest.
