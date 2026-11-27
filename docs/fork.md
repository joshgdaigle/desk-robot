# This fork

Forked from [cgro00/desk-robot](https://github.com/cgro00/desk-robot) at
release v2.2 (commit `7856b55`). The firmware and Python brain are upstream's;
everything below is what this build changes.

## Decisions

| Choice | Instead of | Why |
|---|---|---|
| Retro 1960s tin-toy look, OpenSCAD body in [`hardware/`](../hardware/) | Upstream's V2 printed shell | Our own design; OpenSCAD keeps it parametric and diffable in git |
| Perfboard wiring | Custom PCBs | No PCB order needed; same parts and pins as [wiring.md](wiring.md) |
| Claude via the Anthropic API | OpenRouter (upstream default) | Direct account and billing; set by `LLM_BASE_URL` and `LLM_MODEL` in `server/.env`, no code change |
| Python 3.13 from Homebrew | Any Python 3 | Pinned so the venv matches across rebuilds |

## Pulling upstream changes

```bash
git fetch upstream
git log --oneline main..upstream/main   # what's new
git merge upstream/main
cd server && .venv/bin/pip install -r requirements.txt && .venv/bin/python -m unittest tests/test_*.py
```

## Security notes

The fork is public on GitHub, because forks of public repos can't be made private.
`server/.env`, `firmware/include/secrets.h` and `firmware/.pio/` are git-ignored
by upstream's `.gitignore`; check `git status` before every commit anyway.
