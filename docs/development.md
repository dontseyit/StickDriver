# Development with agents

StickDriver was built with a coding agent. The repository carries what an agent
needs to keep to the project's conventions from its first message.

## What the repository carries

| File | What it does |
|---|---|
| [AGENTS.md](../AGENTS.md) | The instructions an agent reads when a session starts: the docs to read, the commands, the rules and the writing style. |
| `.claude/skills/new-app/SKILL.md` | A Claude Code skill with the steps for adding an app. |
| [writing-apps.md](writing-apps.md) | The app template and the rules. |
| [architecture.md](architecture.md) | The layers and the reasons behind them. |

Agents that follow the AGENTS.md convention read that file on their own. Claude
Code reads it when the repository has no `CLAUDE.md`. It also finds the skill
without any setting.

## How a session goes

1. Start from the `sandbox` branch to build your own tools. It holds the
   framework and the base apps.
2. Describe the app you want. In Claude Code, `/new-app` starts the skill.
3. The agent writes the app, runs the host tests and builds the firmware.
4. Flash the build and check it on the device. The agent cannot see the screen
   or feel the buttons, so that check is yours.
5. Tell the agent what you saw. Repeat from step 3.

## What the tests cover

`pio test -e native` runs on your computer. It covers `mathx/` and three
hardware-free files: the capability rules, the launcher's app order and the
console's URL lookup.

No host test covers a screen or a peripheral. Put the logic you want tested in
`mathx/`, and keep the device check for the rest.
