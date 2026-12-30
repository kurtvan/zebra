# Node prototype

A prototype to try by hand: the node graph as soft, cartoon-shaded 3D shapes, in ink and paper, with only the
wires in colour. It asks three questions before Zebra's own graph changes:

1. Does **zooming into a group** feel right as the way to open it?
2. Is **turning a node** to look at its inputs and outputs useful, or only fun?
3. Can it be **fast** enough beside a show?

It's a program of its own. Zebra doesn't use it, and it reads and writes none of Zebra's files. The graph is made
up: moving a slider changes the picture behind, but nodes can't be added or wired.

```sh
cmake --build build --target gv_node_prototype
build/tools/node_prototype/gv_node_prototype
```

## What to do in it

| Do this | And |
|---|---|
| Pinch, or scroll with Cmd held | Zoom. Close to a group (**Landscape**, and **Sun** inside it), its front opens |
| Double-click a group | Fly into it |
| Esc, or click a step in the trail | Fly back out |
| Scroll, or drag the empty canvas | Move about |
| Drag a node, or a slider | Move it |
| Right-drag a node | Turn it: inputs are named on its left side, outputs on its right |
| Right-drag the empty canvas | Lean the whole graph |
| F | See everything on this level |
| T | Turn the leaning during movement on or off |

The numbers at the top right are what the graphics card takes a frame, for the graph and for the picture behind.

## How it works

- **One world.** A group's inside is a small graph in a hollow in the group (`Places.cpp`). Going in is only
  getting closer, so there's no separate screen to switch to. The hollow's back wall is the scene's picture.
- **One shape.** Nodes, knobs, grooves and pins are all the same rounded block, drawn as copies
  (`Solids.cpp`), first as a shadow, then as an ink outline, then in three flat tones.
- **Text** is stored as distances to each letter's edge (`Lettering.cpp`), so it's sharp at any size and angle.
- **No Dear ImGui.** Its text boxes, menus and lists would have to be made again, or laid flat over the graph.

`Graph`, `View`, `Places`, `Hands` and `Trail` know nothing of OpenGL, and `tests/tools/test_node_prototype.cpp`
tests them.

## Pictures and numbers without a window

| Flag | What it does |
|---|---|
| `--snapshot FILE` | Saves one picture as a PNG |
| `--film FOLDER` | Saves a flight into both groups and back, as numbered PNGs |
| `--measure` | Prints how long frames take, at 2880 x 1800 |
| `--extra-nodes N` | Adds N plain nodes to the scene |
| `--level 0..2`, `--towards 0..1` | Starts on that level, or part of the way there |
| `--turn NODE RADIANS TIP`, `--picked NODE`, `--lean RADIANS` | Poses for a picture |

## How fast it is

Median graphics-card time a frame at 2880 x 1800, all nodes in view (`--measure`, 2026-12-30):

| Nodes | Graph | Processor |
|---|---|---|
| 7 | 1.2 ms | 0.3 ms |
| 107 | 2.5 ms | 0.5 ms |
| 507 | 9.4 ms | 0.9 ms |
| 1507 | 6.5 ms | 0.5 ms |

1507 is faster than 507 because nodes that small are drawn as plain blocks. Simpler shapes for middling sizes
would bring 507 down too. The demo landscape behind takes another 5.7 ms, but that's the scene's cost, not the
graph's.
