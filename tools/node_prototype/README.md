# Node prototype

A prototype to try by hand: the node graph as 3D blocks, in ink and paper, with only the wires and their pins in
colour. It asks three questions before Zebra's own graph changes:

1. Does **zooming into a group** feel right as the way to open it?
2. Does **turning nodes** to see their inputs and outputs make wiring easier?
3. Can it be **fast** enough beside a show?

It's a program of its own. Zebra doesn't use it, and it reads and writes none of Zebra's files. The graph is made
up: moving a slider changes the picture behind, and nodes can be moved and wired, but not added or deleted.

```sh
cmake --build build --target gv_node_prototype
build/tools/node_prototype/gv_node_prototype
```

## What to do in it

| Do this | And |
|---|---|
| Pinch, or scroll with Cmd held | Zoom. Close to a group (**Landscape**, and **Sun** inside it), its front opens |
| Double-click a group | Go into it |
| Drag from a pin | A wire follows. Let go on a pin that takes the same kind (they stand out) to connect it. An input holds one wire |
| Drag from an input with a wire in | Take that wire out: put it in another input, or let go over nothing to remove it |
| Cmd+Z, Shift+Cmd+Z | Undo and redo wiring. Sliders and nodes stay where they are |
| R, or the button in the bottom bar | Turn every node a quarter: Front, Inputs, Back, Outputs. Shift+R goes the other way. A wire in your hand stays there |
| Esc | Puts a wire in your hand back. Or turns the nodes to their fronts. Or if they show, goes back out of the group |
| Click a step in the trail | Go back out to it |
| Scroll, or drag the empty canvas | Move about |
| Drag a node, or a slider | Move it. A slider with a Number wire in has an amount under it |
| Right-drag a node | Turn that one, as far as you like |
| Right-drag the empty canvas | Lean the whole graph |
| F | See everything on this level |
| 1, 2, 3 | The style: Soft, Blocks or Pixels |
| D | The displays: white on black, or black on white |
| - and = | Smaller and bigger pixels, in Pixels |
| T | Turn leaning during movement on or off. It starts off |

Everything follows the hand in the same frame and stops with it: the scrolling macOS adds after your fingers leave
the trackpad is left out. Only two things take time: going in or out of a group, 0.12 s in five hard steps, and turning
every node, 0.1 s in even steps. `Timing.hpp` holds these numbers.

## What a wire moves

The LFO and the band give a number, and a group passes on the numbers of its own sliders to what's inside. Plugged into a
slider, a number moves it as in Zebra: by (number - 0.5) x **amount** x the slider's whole range. So at 0 it's still, and
at 1 it moves over the whole range (with the handle in the middle). Below 0 it goes the other way.

The slider's handle stays where you put it. The grey band is as far as the wire can move it, and the small open square is
where it has it now.

Wires of the other kinds (picture, field, audio, 3D) can be changed too, but nothing comes of it: they're only drawn.

## The displays

Some nodes have a small drawing on them of what their settings do, in the spirit of the little screens on Elektron's
machines. They're only to look at: the sliders are the controls. Every one is drawn from the settings as their wires
have them now, so it answers a slider in the same frame. Nothing in them moves unless something in the node does.

| Node | Display |
|---|---|
| Audio in | The sound |
| Band | Bars hopping with the sound, the tallest as high as it's loud, in a frame as tall as **Level**. The marks beside it are quarters |
| Octaves | A mountain that gets smaller and smaller bumps. The squares count the octaves |
| Contrast | A ball, half black and half white, with fewer greys between as **Contrast** goes up |
| LFO | Six seconds of its wave, with a ball on it where it is now. **Rate** squeezes the wave together. The largest amount it's wired into makes it taller |
| Light | The sun, across the sky with **Turn** (straight ahead is the middle) and higher with **Tilt**. The block's shadow falls away from it, longer as it sinks |

Noise, Field ground, Viewport and Output have previews instead: there, the picture is the point. A group shows the
screen of one node inside that it names (**Sun** shows its Light's), or if it names none, its picture (**Landscape**).

To add a display: a value in `Screen` (`Graph.hpp`), and an entry and a drawing in `Displays.cpp`.

Two of them bend the truth a little so they can be read at this size. Each octave's bumps are 1.7 times narrower than the
last one's instead of 2, or the last would be too small to see. A shadow is drawn shorter than it would be, more so the
longer it is, so that the longest still fits.

## The styles

| Style | Shapes | Shade | Wires |
|---|---|---|---|
| 1 Soft | Rounded and puffed up | Three tones | Tubes |
| 2 Blocks | Right angles | One, flat | Right-angled, 2 points wide |
| 3 Pixels (the usual) | Right angles, in big pixels | One, as a chequer | Right-angled, one big pixel wide (2 points) |

A style changes the nodes, wires, pins, sliders, text and displays. **It never changes pictures**: the landscape behind
and the previews are drawn at full size, and look the same in all three.

The numbers at the top right are what the graphics card takes a frame, for the graph and for the picture behind.

## How it works

- **One world.** A group's inside is a small graph in a hollow in the group (`Places.cpp`). Going in is only
  getting closer, so there's no separate screen to switch to. The hollow's back wall is the scene's picture.
- **One shape.** Nodes, sliders and pins are all the same block, drawn as copies (`Solids.cpp`).
- **Pixels** draws the blocks and wires on a small paper, which is laid over the picture enlarged
  (`BigPixels.cpp`). Outlines are found there, where one surface meets another, so they're always one pixel wide.
  Previews are left clear on it and filled in at full size.
- **Displays** are lines, discs, boxes and triangles (`Sketch.cpp`), made once for every style from a few figures
  (`Figures.cpp`). In Pixels they're filled in dot by dot (`Dots.cpp`): each dot is exactly one big pixel, all black or
  all white. The other styles draw them smoothly (`DisplayPainter.cpp`).
- **No perspective.** Nodes are solid blocks, but every one is seen from the same angle, and things are as big near as
  far (`View.cpp`). So a node doesn't change as it moves across the window, and looked at straight on it shows one side.
- **Wires** go round nodes and keep apart (`Route.cpp`), and are measured in pixels, not in the world's units, so
  they're as thin close up as far away (`Lines.cpp`). They leave from the middle of a node's side, and stay at right
  angles on the screen however nodes are turned (`Seen.cpp`).
- **R turns each node in place**, just as right-dragging it does. A side is too thin for the names of its pins, so they're
  on tags beside it.
- **Numbers** follow the wires to the sliders they move, every frame (`Signals.cpp`).
- **Text** is stored as distances to each letter's edge (`Lettering.cpp`), so it's sharp at any size and angle.
  Pixels uses Dear ImGui's own pixel font, its dots smaller than a big pixel so it can be read.
- **No Dear ImGui.** Its text boxes, menus and lists would have to be made again, or laid flat over the graph.

Everything in the library `gv_node_prototype_model` (`CMakeLists.txt`) knows nothing of OpenGL, and
`tests/tools/test_node_prototype*.cpp` test it.

## Pictures and numbers without a window

| Flag | What it does |
|---|---|
| `--snapshot FILE` | Saves one picture as a PNG |
| `--film FOLDER` | Saves a trip into both groups and back, turning every node on the way, as numbered PNGs, 50 a second |
| `--film-displays FOLDER` | The same of sliders being moved, in the scene and in Sun, for their displays |
| `--measure` | Prints how long frames take, at 2880 x 1800 |
| `--extra-nodes N` | Adds N plain nodes to the scene |
| `--level 0..2`, `--towards 0..1` | Starts on that level, or part of the way there |
| `--style 1..3`, `--pixel POINTS` | The style, and the size of a big pixel |
| `--displays dark` or `light` | White on black (the usual), or black on white |
| `--slide NODE ROW SHARE` | Sets a slider, 0 to 1 of the way along. Can be given more than once |
| `--turn-all QUARTERS` | Turns every node this far: 0.5 is halfway to the first side |
| `--drag-wire NODE ROW X Y` | Drags a wire from a node's pin (row -1: its own output) to a place in the window, in points |
| `--turn NODE RADIANS TIP`, `--picked NODE`, `--lean RADIANS` | Poses for a picture |

## How fast it is

The graph's median graphics-card time a frame at 2880 x 1800 in Pixels, all nodes in view, smoothed edges included
(`--measure`, 2026-12-30, with no other Zebra or prototype running). This was before the displays, and hasn't been
measured again since:

| Nodes | Graphics card | Processor |
|---|---|---|
| 7 | 0.9 ms | 0.4 ms |
| 107 | 0.9 ms | 0.5 ms |
| 507 | 0.9 ms | 4.3 ms |
| 1507 | 0.6 ms | 1.4 ms |

1507 nodes can be faster than 507 because nodes that small are drawn as plain blocks. The demo landscape behind
takes another 6 to 7 ms, but that's the scene's cost, not the graph's. Together they fit in the 16.7 ms of a 60 fps
frame. Soft takes longer: it was last measured before the perspective went, at 12.8 ms with 507 nodes.

The processor's times are rough: `--measure` waits between frames, and macOS slows a core that keeps going to sleep.
