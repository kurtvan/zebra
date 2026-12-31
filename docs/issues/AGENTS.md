# Rules for agents picking up a ticket

You were given a ticket: a GitHub issue in `kurtvan/zebra`, e.g. `A3` (#48). **GitHub Issues are the source of truth.** Read this file, then the ticket (`gh issue view <n> --comments`), then its project's parent issue (linked at the bottom of the ticket), then the files the ticket lists under **Read first**. For how the code fits together, read sections 1–2 of `docs/code-map.md` and only the sections for the folders you touch, not the whole file. For where your ticket fits in the bigger picture, see the latest dated roadmap in `docs/` (currently `docs/2026-12-30-roadmap.md`).

## 1. Before you start
- The ticket's **Grill notes** section and later comments record decisions made after it was written. They override the rest of the body.
- Check that every ticket under **Depends on** (also shown as GitHub's "blocked by" links) is closed. If one isn't, stop and say so.
- If the ticket has an **Open question** with no default, stop and ask. If it gives a default, use that default and mention it in your PR.
- Work in your own git worktree, on a branch named `<id>-<short-slug>` (e.g. `a3-preset-stepping`) taken from an up-to-date `main`. Other agents are working in parallel, so don't share a checkout or a `build/` directory.

## 2. Size
- Aim for **about 500 changed lines** (`git diff --stat main`, tests included). **1,000 is the hard limit.**
- If you're heading past 1,000, stop. Propose a split in the PR description or ask, and don't push a giant PR.
- Stay inside the ticket's **Scope**. Anything you notice outside it goes in the PR under "Follow-ups". Don't fix it. The coordinator turns follow-ups into `triage` issues.

## 3. Build and test
```sh
scripts/check.sh                      # configure, build, ctest -j: errors, failing tests, one summary line
scripts/check.sh --build-only         # skip the tests
scripts/check.sh --tests <regex>      # only matching tests (a build type, Release or Debug, also works)
scripts/check.sh --long                # also the minutes-long soak tests: run it when you touch presets, memory or caches
```
- Builds share a compiler cache between worktrees when `ccache` is installed (hits: `ccache -d ~/Library/Caches/zebra-ccache -s`; off: `-DGV_CCACHE=OFF`). A test file gets its folders from `tests/TestDirs.hpp`: don't put a full path in a compile definition, or that target never hits.
- `scripts/check.sh` shares the cores with builds already running; `GV_BUILD_JOBS=N` sets the number.
- **Never** run raw `cmake --build` or `ctest` and read the full output: it fills your context for the rest of the run. The script prints only compiler errors and warnings, failing tests and a summary line, and puts the full logs in `build/check-*.log` (grep those if you need more).
- Every ticket lists **Tests** you must add. They must fail without your change and pass with it.
- New node types follow the existing pattern: one `NodeDef` in `src/model/nodes/<Type>Node.cpp`, its UI in `src/app/nodes/<Type>Node.cpp`, and its tests in `tests/nodes/test_<type>.cpp`, added to `GV_NODE_TESTS` in `tests/CMakeLists.txt`. `test_node_types.cpp` fails if any of these is missing.
- **A setting a wire can move is a uniform. Never write its value into shader text.** `tests/engine/test_modulation_uniforms.cpp` walks every node type and fails if moving a wireable setting changes any shader text. A new node is covered by itself.
- Put pure logic (maths, layout, routing, lists) in functions with no ImGui or GL, so it can be unit tested. Keep the drawing code thin.
- GPU behaviour gets a test in `tests/gl/`. These tests skip themselves when there's no GL context.

## 3b. Reading code
- Search for the symbol (`grep -n`), then read only that line range. Read a whole file only if it is small or you are rewriting it.
- Keep tool output short: pipe anything long through `tail -30` or `grep`.

## 4. Never launch the real app
- **Never** run `./build/src/zebra` without `--smoke`. A normal launch opens the user's real show, restores their crash-recovery file and rewrites their settings. `--help` doesn't exist: unknown flags are ignored and the app starts normally.
- For a headless check, run against a copy of `examples/field-space/field-space.json` (five scenes, no files needed) in a temp directory: `--smoke --smoke-seconds 20 --smoke-cut-every 2 [--smoke-editor-snapshot FILE] <copy>`. To find other flags, read `src/app/AppOptions.hpp`, which documents each one.
- **Never smoke-run `tests/fixtures/govtech-nov-6th.json`.** It holds paths into the user's `~/Movies`, so the app reads their real videos, sandboxed or not.
- `--smoke` keeps its settings, library, thumbnails, recovery copy, layout and logs in a scratch folder, never the user's real `~/Library` ones. By default the folder is a fresh temp folder, removed when the run ends. `--smoke-home DIR` keeps it in DIR (needed to run `--smoke-crash` and then `--smoke-recover`). `--smoke-settings FILE` starts from a read-only copy of FILE.
- **Still sandbox every run** with `CFFIXED_USER_HOME=<your scratch>/fakehome`, holding `cp -c` copies of any settings you need, as a second guard. Never touch the user's real settings, shows, `~/Documents` or `~/Movies`.
- Anything that needs a real window or hands (trackpad, drag, click) goes in the PR as a **Hand check** list for the user to try.
- **Check snapshots with numbers first.** `build/tools/image_stats/gv_image_stats FILE [--grid 4x3]` prints size, mean and spread of brightness, and the near-black share (a black frame says ~100%). Use it while iterating. Look at an image once at the end at most (twice at the very most), downscaled to about 1000 px wide (`sips -Z 1000 in.png --out small.png`). Every image you read stays in your context until the run ends.

## 5. Code style
- Match the code around you: `auto f() -> T`, `///` doc comments on declarations, `//!<` for fields, `.clang-format`.
- **Readability (the user, 2026-12-02: the codebase is hard to understand).** For all new code, and code you touch:
  - **Functions:** aim for under 40 lines. Over 80 needs a reason in the PR.
  - **Files:** aim for under 500 lines. Over 800 means split it (ask the coordinator if that would widen your ticket).
  - **Names say what happens:** a verb plus an object (`DrawSceneRow`, `PrepareSceneOnLane`, `MixTrackAudioForTick`). No `Do…`, `Handle…`, `Process…` or `Update…` that hides what's done, and no abbreviations.
  - **Every file starts with 2–3 lines** saying what it's for and where it fits (see `docs/code-map.md`).
  - **Code should read beautifully (the user, 2026-12-03).** Like this:
    ```cpp
    void RenderVideo(const gv::app::RenderChoices& choices) override
    {
        auto file = gv::app::ChooseSaveFile(
            "Render Video",
            m_document.Title() + ".mp4", "mp4");

        if (!file)
            return;

        StartVideoRender(*file, choices);
    }
    ```
    - **Lines under 100 columns** (`.clang-format`'s `ColumnLimit`). Put a long call's arguments on their own lines.
    - **Early returns.** Check what stops the function first and return, so the main work isn't nested inside an `if`. Not `if (auto file = Choose()) Start(*file);`.
    - **Name values before testing them.** Pull a long expression out of a condition into a named variable (`const bool sceneIsLive = …; if (sceneIsLive)`). No init-statements in `if`, no nested ternaries.
    - **Blank lines between steps,** so a function reads as a short list of what it does.
    - **Names say what a thing is,** not where it goes. `EncoderSettings encoding`, not `VideoWriterSettings output`.
    - **Format what you touch** with the repo's `.clang-format`. Don't reformat whole files you aren't otherwise changing: it buries the real change. The big-file splits reformat their files in full.
      - clang-format **is installed**, inside Xcode, not on the PATH. Format just your changed lines with:
        `T=/Applications/Xcode.app/Contents/Developer/Toolchains/XcodeDefault.xctoolchain/usr/bin; git diff -U0 origin/main -- '*.cpp' '*.hpp' '*.mm' | python3 $T/clang-format-diff.py -p1 -i -binary $T/clang-format`
  - **Boy scout rule: every function you touch leaves in this style** (the user, 2026-12-03). It's not optional, and it applies to fixes and feature tickets alike. When you change any line of a function, bring the **whole function** up to the rules above: early returns, named conditions, lines under 100, blank lines between steps, a clear name. Split it if it's over 40 lines. Pull a part you change out of a long function into a well-named helper. Keep this to the functions you touch: don't rewrite unrelated code. Mention the tidied functions in the PR. Reviewers check it.
  - The biggest files are being split by tickets #316–#321. Don't start those splits inside a feature ticket.
- Write error messages and UI text for the artist, in plain words. Validation messages start with the node's `Label()`.
- Every edit to the show goes through the undo system (`NodeContext::Edit` / `EditOnce` / `EditPerformance`, or the `GraphActions` the editor already uses).
- If you change the show file format, old files must still open (add a migration or a default). Add a round-trip test in `tests/model/test_performance_json.cpp`.

## 6. Git and PR
- Stage explicit paths (`git add src/... tests/...`). **Never `git add -A`.**
- Open one PR per ticket against `main`. Title: `<ID>: <ticket title>`. The first line of the body is `Closes #<issue>`, so merging closes the ticket.
- A ticket too big for one PR gets several. Only the last says `Closes #<issue>`; the others say `Part of #<issue>`, so the ticket stays open until it's finished.
- PR body:
  - What changed and why, in a few lines.
  - Every item under **Done when**, ticked, with the test that proves it.
  - Any default you picked for an open question.
  - **Screenshots, if the PR changes anything people can see** (the user, 2026-12-25): one to three, each with a line saying what to look at. Before and after for a changed look. Say so if you couldn't take one.
    - `scripts/pr-picture.sh <PR number> <picture> "what it shows"` uploads one and prints the Markdown to paste.
    - **The repository is public, and a picture stays in its history even after it's deleted.** Look at each one before uploading it. Only Zebra's own window or picture, from a sandboxed run with a test show.
    - **Never in a picture:** the user's shows, videos or photos; camera pictures or people; the desktop, other windows or notifications; file paths with a home folder; names, email addresses, passwords or keys. If in doubt, don't upload it, and say so in the PR.
  - The **Hand check** list.
  - Follow-ups.
- Don't edit issues (body, labels or board status). The coordinator does that.

## 7. Questions and when you're stuck
**You can always ask the user.** Questions are welcome: about unclear requirements, a choice the ticket doesn't settle, a size that's heading past 1,000 lines, or a split. Don't guess to avoid asking.
1. **Push-notify the user** with the `PushNotification` tool (it reaches their phone). Keep it to one line under 200 characters: the ticket ID, then the question, e.g. `A3 #48: folder has 1 preset, should ▶ do nothing or jump to the library?`. If you don't have the tool, skip this step: the coordinator notifies them when it gets your report.
2. **Then stop** and end your turn with the full question, its context and the options you see. The user answers in the coordinator chat, and the coordinator sends the answer back to you, so you continue with your work intact.

The same applies when you're stuck: write down what you found and what you'd need. A clear "blocked because X" is better than a guess that widens the ticket.
