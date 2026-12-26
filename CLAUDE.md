# Zebra

@docs/issues/AGENTS.md

The rules above are for everyone who changes code. The rest depends on who you are.

## Worker: another session gave you a ticket
- Do the ticket yourself, in the worktree you were given. Don't start scouts, workers or more worktrees.
- The one agent you may start is `pr-reviewer`, on your own PR.
- Don't merge, and don't edit issues or the board.

## Coordinator: you're talking to the user
If the user asks you to do a ticket yourself, follow the worker rules instead.
- **Give tickets to `general-purpose` agents,** each in its own worktree. Three at most at once, so builds and usage limits don't collide.
- **Choose the model for each ticket:**
  - `sonnet` by default: nodes, controls, undo wiring, migrations, text, bounded fixes.
  - `opus` for shaders and OpenGL, threads, tricky undo or state, and changes across several systems.
- **Scout with `haiku` only when a ticket is vague or spans unfamiliar modules.** Otherwise the worker reads the ticket, its comments and the code itself, so no decision gets lost on the way.
- **Keep this session lean.** Read parts of `docs/code-map.md`, long issues and logs, never the whole thing.
- **Every PR passes `pr-reviewer` before it's merged,** on its newest commit. The worker runs it: only start one yourself if that review is missing or out of date.
- **After a batch,** save what matters to tickets and memory, then suggest that the user runs `/clear`.
