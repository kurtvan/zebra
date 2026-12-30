# Examples

Files you can load in Zebra. They're also test fixtures: `tests/gl/test_example_shaders.cpp` checks that every
shader here loads, compiles and draws, and `tests/model/test_example_shows.cpp` that every show opens.

## A show with a timeline (`timeline-render/`)

`timeline-render.json` is a 32-second show made to be rendered as a phone video. Open it with **File > Open**.

- **Timeline:** one track, **Beat**, holding `beat.m4a` (a 120 bpm beat made for this example). Its clip path
  is relative, so the show finds the music beside it wherever the folder is.
- **Scene cues:** **Pulse** at 0:00, **Drift** at 0:16, **Pulse** again at 0:24.
- **Pulse:** a box that jumps on every kick (an Audio In following the timeline, into an Envelope, into the
  box's Height), lit by a sun that circles it (an LFO into the light's Turn).
- **Drift:** a tall slab seen from below, its light breathing with the music and the camera swaying.
- **Canvas:** 1080 x 1920, the Phone vertical size.

### Rendering it

1. **File > Render Video…**, pick **Phone vertical** (it's already the show's size), then **Render…**.
2. Choose where to save. When it's done, Zebra chimes and the dialog offers **Reveal in Finder**.

Saving the show writes the music's full path, so keep a copy of the folder if you move it afterwards.

## The README's pictures (`showpieces/`)

Three colourful shows from the pictures at the top of the main README, each one scene and no files:

- `glowing-rings.json`: **Particles** streaming off two tilted **Toruses** and a **Sphere**, in one **Camera**.
- `neon-hall.json`: the 3D shapes hall (below) under a pink light and a blue one, with fog. The pillars glide past
  for ever: an **LFO** moves the row by exactly one gap, then starts again.
- `liquid-colour.json`: **Noise**, bent by more noise, wrapped round the middle by **Polar** and coloured by a
  **Draw field**. One **LFO** turns it, another bends it more and less.

## Field space operations (`field-space/`)

`field-space.json` has five scenes, each a field drawn as a picture. Four go through the Field space node: **Warped
stripes** (Offset by a noise field), **Noise that tiles** (Octaves, Make periodic, Scale), **Rays from the
centre** (Polar) and **Mirrored sine octaves** (Octaves of a sine, Rotate, Repeat with mirror). **Rings from a formula** is one Expression node.

## 3D shapes (`shapes/`)

`shapes.json` is a pillared hall: a Plane for a floor, a Sphere inside a spinning Torus, and one Box seen as ten
pillars. Five **Transforms** place the Box in a row, **Join objects** makes the row one object, and one more
Transform puts the whole row on the other side.

## Particles (`particles/`)

`particles.json` has one scene, **Embers**: glowing dots rise off a box, drift as an **LFO** sways the **Particles**
node's **Wind X**, and fade. The box hides those behind it. Things to try: an **Envelope** into **Flow** or **Brightness**, more
**Turbulence**, or **Gravity** above 0 so they fall.

`smoke.json` is a plume of smoke: **Noise** into **Octaves** into **Push**, set to **Swirl**, and an **LFO** slides the
noise slowly upwards. Things to try: **Push amount**, or an **Expression** like `x * 4` into **Where**, so the smoke
only starts on one side.

## Pictures on shapes (`materials/`)

`materials.json` is a dark room with two screens and a ball, all three showing what a second **Camera** sees: a ring
turning. The ring and the floor are painted with one noise picture (a **Draw field**) through a **Material** each,
tiled and slid along by the same LFO. The screens are Unlit, so they glow in the dark. Wire a preset or a video into
their Material's Picture instead to see it on both.

## One picture over another (`picture-layers/`)

`picture-layers.json` puts a turning ring, seen by a **Camera**, in the bottom right corner over warped stripes. A
**Place picture** crops it, scales it, tips it over a little and leaves the rest of the frame see-through, and a
**Blend** set to On top lays it over the stripes. The bass (an **Audio In** through a **Band** and an **Envelope**)
moves its **Scale**. Wire a video or a preset in place of the Camera or the stripes to layer those instead.

## A landscape made from fields (`field-landscape/`)

`field-landscape.json` flies over endless hills: Noise into Octaves into a **Field ground**, with a lumpy ball
(a **Field shape**: Length plus 3D Noise) and a Box standing in them, a low sun and some fog, all in one
**Camera**.

`bursts.json` has one scene, **Bursts on the beat**: a **Sphere** throws off 2,500 dots each time a **Beat** node hears
one, and they slow down, shrink and fade within two seconds. Play it some music. Things to try: a **Threshold** on an
**Envelope** in place of the Beat, an Envelope into **Burst size**, or another shape into **Emit from**.

## Riding a moon (`moon/`)

`moon.json` has one scene: a moon goes round a planet, and the **Camera** rides it. The moon, moved by a
**Transform** and swung round by a second one (a Saw **LFO** into its **Rotate Y**), is wired into the Camera's
**Ride on**, and the planet into **Look at**. The Camera's X, Y and Z say where it sits from the moon's middle.
Things to try: turn **Turn with it** off, or take the planet out of **Look at** to face the way the moon does.

## A Lissajous from one LFO (`lissajous/`)

`lissajous.json` moves a ball round a 3:2 Lissajous curve. One Saw **LFO** feeds two **Sine** nodes (in the Add
menu's maths folder): one with **Turns** 3 moves a **Place picture** left to right, one with **Turns** 2 moves it
bottom to top. The ball is a **Sphere** seen by a **Camera**. Change the LFO's **Cycle without a clock** to change
the speed of the whole curve (while a MIDI clock runs, its beats set the speed). Things to try: a **Phase** of 0.25
on one Sine, or other whole Turns.

## ISF shaders (`isf/`)

| File | What it is |
| --- | --- |
| `endless-terrain.fs` | An endless flight down a winding valley of fractal mountains, with fog, haze, water and a low sun. |

### Loading one

1. Add an **ISF shader** node, press **Choose...** and pick the `.fs` file.
2. Wire its Picture out into the **Viewport** (or a switcher or effect).
3. Set **Resolution** to ½ if the frame rate drops. Raymarched shaders cost per pixel, so ½ is about 4x cheaper.

### Making it move with the music

Every float, bool and choice input takes a Number wire. For example:

- **Envelope** following the bass → **Height**: the mountains rise with each kick.
- **LFO** (slow sine) → **Sway**: the valley winds more, then less.
- Envelope → **Fog** or **Sun angle** for washes of light; LFO → **Camera height** to swoop.

### Endless terrain inputs

All 0..1 except Loop length.

| Input | What it does |
| --- | --- |
| Speed | How fast you fly. Changing it never jumps: the distance travelled builds up frame by frame (**Reset** on the node flies back to the start). |
| Sway | How much the valley winds, and the camera banks into its curves. |
| Height | Mountain height. |
| Roughness | Smooth rolling hills (0) to jagged, craggy peaks (1). |
| Fog | Clear air (0) to thick valley fog (1). |
| Sun angle | The sun on the horizon (0) to high overhead (1). |
| Camera height | Skimming the ground (0) to flying high above it (1). |
| Loop length | 0: the landscape never repeats. Above 0: it repeats seamlessly after that many seconds of flight at the starting Speed (rounded to 4 seconds). |
