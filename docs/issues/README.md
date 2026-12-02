# Issues

Tickets live in **GitHub Issues** (`kurtvan/zebra`), not in this folder.

- **Projects** are parent issues labelled `project`, with one label each (`project:A` … `project:J`). Their tickets are sub-issues, so each parent shows a progress bar.
  - A: Navigation and play, #45
  - B: Organization and layout, #52
  - C: Signals and modulation, #60
  - D: ISF shaders, #67
  - E: Picture routing, #94
  - F: 3D landscapes, #175
  - G: Housekeeping (build, tooling, app plumbing), #192
  - H: Library, #205
  - I: Render to video, #254
  - J: Maths fields, #286
- **Tickets** are one PR each: a vertical slice of about 500 changed lines (1,000 at most), with its own tests, that an agent can pick up from a clean context. Their sizes are labelled `size:S`, `size:M` and `size:L`. Dependencies use GitHub's "blocked by" links.
- **Status** is the Status column on the project board, https://github.com/users/kurtvan/projects/1: Triage → Todo → Blocked → In progress → In review → Done, plus Parked. A PR whose body says `Closes #N` closes its ticket on merge.
- **New ideas** are issues labelled `triage`, filed as a sub-issue of the project they belong to (Housekeeping #192 when none fits). The coordinator grills each one into a ticket (scope, tests, size, project) and moves it to Todo. Nothing gets built without a ticket.
- **Decisions** made after a ticket is written go in its **Grill notes** section (and a comment).
- **Agents:** read `AGENTS.md` first.

**Order of work:** the latest dated roadmap, currently `docs/2026-12-01-roadmap.md`.

Background: `docs/2026-11-24-node-graph-usability-improvements.md` (the original idea dump) and `docs/2026-11-21-technical-isf-shaders.md` (project D).

## How the work runs
- **Several agents run in parallel** when their tickets touch different areas. The coordinator (the main Claude chat) starts an agent on the next Todo ticket and moves it to In progress. When its PR opens, the ticket moves to In review and the next one starts. Tickets whose dependencies are still open are skipped, and so is anything in `GraphEditor.cpp` while another open PR touches it.
- **Before a ticket starts**, the coordinator rereads it and asks about anything still unclear (a just-in-time grill).
- **Notifications:** the coordinator posts in the chat and sends a push notification when a PR opens, an agent is blocked, or a ticket needs splitting.
