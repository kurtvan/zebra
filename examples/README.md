# Examples

Files you can load in Zebra. They're also test fixtures: `tests/gl/test_example_shaders.cpp` checks that every
shader here loads, compiles and draws.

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
