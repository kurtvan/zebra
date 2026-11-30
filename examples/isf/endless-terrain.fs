/*{
    "ISFVSN": "2",
    "DESCRIPTION": "Fly forever down a winding valley of fractal mountains, through fog and haze towards a low sun. Wire Envelopes and LFOs into any slider. Loop length repeats the scenery seamlessly after that many seconds of travel at the starting Speed; 0 never repeats.",
    "CREDIT": "Zebra examples",
    "CATEGORIES": ["Generator", "Landscape"],
    "INPUTS": [
        { "NAME": "speed", "LABEL": "Speed", "TYPE": "float", "DEFAULT": 0.4, "MIN": 0.0, "MAX": 1.0 },
        { "NAME": "sway", "LABEL": "Sway", "TYPE": "float", "DEFAULT": 0.5, "MIN": 0.0, "MAX": 1.0 },
        { "NAME": "height", "LABEL": "Height", "TYPE": "float", "DEFAULT": 0.5, "MIN": 0.0, "MAX": 1.0 },
        { "NAME": "roughness", "LABEL": "Roughness", "TYPE": "float", "DEFAULT": 0.5, "MIN": 0.0, "MAX": 1.0 },
        { "NAME": "fog", "LABEL": "Fog", "TYPE": "float", "DEFAULT": 0.4, "MIN": 0.0, "MAX": 1.0 },
        { "NAME": "sunAngle", "LABEL": "Sun angle", "TYPE": "float", "DEFAULT": 0.15, "MIN": 0.0, "MAX": 1.0 },
        { "NAME": "cameraHeight", "LABEL": "Camera height", "TYPE": "float", "DEFAULT": 0.3, "MIN": 0.0, "MAX": 1.0 },
        { "NAME": "loopLength", "LABEL": "Loop length", "TYPE": "float", "DEFAULT": 0.0, "MIN": 0.0, "MAX": 120.0 }
    ],
    "PASSES": [
        { "TARGET": "travel", "PERSISTENT": true, "FLOAT": true, "WIDTH": 1, "HEIGHT": 1 },
        {}
    ]
}*/

// An endless, raymarched heightfield landscape.
//
// Pass 0 keeps the journey in the 1 x 1 "travel" buffer: (tile, distance into the tile, ground height under the
// camera). Distance grows by speed x TIMEDELTA each frame, so modulating Speed never makes the camera jump.
//
// Precision: the world is cut into tiles 64 units long along the travel axis (z). Everything is worked out
// relative to the camera's tile, and the noise lattice adds the tile back as an exact integer, so the picture
// stays sharp however long the run. Every z frequency here (noise octaves, the valley's curves) fits a whole
// number of times into a tile, so crossing into the next tile is invisible.
//
// Loop length: the scenery repeats every P units (a multiple of 4). The noise lattice wraps in z every P units
// and the valley's curves fit a whole number of times into P, so the wrap is invisible too.

const float kTile = 64.0;        // world units per tile; 64 x every lattice frequency is a whole number
const float kUnitsPerSpeed = 2.5; // world units per second at Speed 1 (the default Speed 0.4 is 1 unit/s)
const float kFar = 60.0;         // furthest a ray ever looks
const float TAU = 6.2831853;

int gTile;      // the camera's tile, as a whole number (0 when looping)
int gPeriod;    // the loop in world units, or 0 for endless
float gPathLen; // the length the valley's curves repeat over: the tile, or the loop
float gHeight;  // mountain height in world units
float gGain;    // how much each noise octave adds
float gErosion; // how much steep slopes smooth the octaves above them
float gWater;   // water level

int Wrap(int z, int m)
{
    int r = z % m;
    return r < 0 ? r + m : r;
}

float Hash(int x, int z, uint seed)
{
    uint h = uint(x) * 0x8da6b343u ^ uint(z) * 0xd8163841u ^ seed * 0xcb1ab31fu;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return float(h) * (2.0 / 4294967295.0) - 1.0;
}

// Value noise in -1..1 and its gradient (in lattice cells), at p in tile-relative world units, with `s` lattice
// cells per unit. s is a power of two from 0.25 up.
vec3 Noised(vec2 p, float s, uint seed)
{
    vec2 x = p * s;
    vec2 i = floor(x);
    vec2 f = x - i;
    vec2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    vec2 du = 30.0 * f * f * (f * (f - 2.0) + 1.0);
    int cx = int(i.x);
    int z0 = int(i.y) + gTile * int(kTile * s);
    int z1 = z0 + 1;
    if (gPeriod > 0)
    {
        int m = int(float(gPeriod) * s);
        z0 = Wrap(z0, m);
        z1 = Wrap(z1, m);
    }
    float a = Hash(cx, z0, seed);
    float b = Hash(cx + 1, z0, seed);
    float c = Hash(cx, z1, seed);
    float d = Hash(cx + 1, z1, seed);
    float k1 = b - a;
    float k2 = c - a;
    float k4 = a - b - c + d;
    return vec3(a + k1 * u.x + k2 * u.y + k4 * u.x * u.y, du * vec2(k1 + k4 * u.y, k2 + k4 * u.x));
}

// The valley's centre line: x at tile-relative z.
float Path(float z)
{
    float k1 = max(1.0, floor(gPathLen / 16.0 + 0.5));
    float k2 = max(1.0, floor(gPathLen * 3.0 / 64.0 + 0.5));
    return sway * 2.0 * (sin(TAU * k1 * z / gPathLen) + 0.45 * sin(TAU * k2 * z / gPathLen + 1.3));
}

// Eroded fractal noise: `lod` octaves, the last one faded in by its fraction, so distance never pops.
float Fbm(vec2 p, float lod)
{
    float total = 0.0;
    float amplitude = 0.5;
    float s = 0.25;
    vec2 slope = vec2(0.0);
    for (int i = 0; i < 9; i++)
    {
        float weight = clamp(lod - float(i), 0.0, 1.0);
        if (weight <= 0.0)
            break;
        vec3 n = Noised(p + vec2(float(i) * 7.31, 0.0), s, uint(i));
        slope += n.yz;
        total += weight * amplitude * n.x / (1.0 + gErosion * dot(slope, slope));
        amplitude *= gGain;
        s *= 2.0;
    }
    return total;
}

float Ground(vec2 p, float lod)
{
    float valley = smoothstep(0.4, 3.0, abs(p.x - Path(p.y)));
    return gHeight * (0.45 + 1.2 * Fbm(p, lod)) * mix(0.12, 1.0, valley);
}

// Octaves worth drawing at distance t: about one per halving of a pixel's footprint.
float Lod(float t)
{
    return clamp(log2(RENDERSIZE.y * 0.4 / max(t, 0.01)), 3.0, 9.0);
}

vec3 SunDirection()
{
    float elevation = mix(-0.03, 1.3, sunAngle);
    return normalize(vec3(0.45 * cos(elevation), sin(elevation), 0.9 * cos(elevation)));
}

void Setup(vec4 state)
{
    gTile = int(state.r);
    float requested = loopLength;
    gPeriod = requested < 0.5 ? 0 : int(max(4.0, 4.0 * floor(requested / 4.0 + 0.5)));
    gPathLen = gPeriod > 0 ? float(gPeriod) : kTile;
    gHeight = 0.15 + 2.4 * height;
    gGain = mix(0.4, 0.62, roughness);
    gErosion = mix(1.2, 0.15, roughness);
    gWater = gHeight * 0.05;
}

// Pass 0: move along, and find the ground ahead for the camera to ride over.
vec4 Travel()
{
    vec4 state = FRAMEINDEX == 0 ? vec4(0.0) : texelFetch(travel, ivec2(0), 0);
    Setup(state);
    float tile = state.r;
    float z = state.g + speed * kUnitsPerSpeed * clamp(TIMEDELTA, 0.0, 0.25);
    if (gPeriod > 0)
    {
        z = mod(tile * kTile + z, float(gPeriod));
        tile = 0.0;
    }
    else
    {
        float whole = floor(z / kTile);
        tile += whole;
        z -= whole * kTile;
    }
    Setup(vec4(tile, z, 0.0, 0.0));
    // A smooth maximum of the ground just behind to a little ahead, so the camera clears hills before it gets there.
    float sum = 0.0;
    for (int i = 0; i < 7; i++)
    {
        float at = z - 0.3 + float(i) * 0.35;
        sum += exp(max(Ground(vec2(Path(at), at), 4.0), gWater) / 0.08);
    }
    return vec4(tile, z, 0.08 * log(sum / 7.0), 1.0);
}

vec3 SunColour(vec3 sun)
{
    return mix(vec3(1.0, 0.42, 0.18), vec3(1.0, 0.9, 0.78), smoothstep(-0.02, 0.5, sun.y)) * 2.4;
}

vec3 Haze(vec3 sun)
{
    return mix(vec3(0.8, 0.5, 0.48), vec3(0.55, 0.66, 0.82), smoothstep(0.0, 0.6, sun.y));
}

vec3 Sky(vec3 ro, vec3 rd, vec3 sun)
{
    float day = smoothstep(0.0, 0.6, sun.y);
    vec3 zenith = mix(vec3(0.1, 0.12, 0.36), vec3(0.1, 0.26, 0.62), day);
    vec3 colour = mix(Haze(sun), zenith, pow(max(rd.y, 0.0), 0.4));
    float toSun = max(dot(rd, sun), 0.0);
    vec3 sunColour = SunColour(sun);
    colour += sunColour * (0.18 * pow(toSun, 5.0) + 0.2 * pow(toSun, 90.0));
    colour += sunColour * 3.0 * smoothstep(0.9994, 0.9997, toSun);
    // A cloud deck far above, lit from the sun's side.
    if (rd.y > 0.01)
    {
        float tc = (gHeight + 3.0 - ro.y) / rd.y;
        vec2 pc = ro.xz + rd.xz * tc;
        float n = 0.0;
        float a = 0.5;
        float s = 0.25;
        for (int i = 0; i < 4; i++)
        {
            n += a * Noised(pc, s, uint(40 + i)).x;
            a *= 0.5;
            s *= 2.0;
        }
        float cover = smoothstep(0.0, 0.45, n) * exp(-tc * 0.025);
        vec3 lit = mix(Haze(sun) * 1.1, sunColour * 0.55, 0.4 + 0.6 * pow(toSun, 3.0));
        colour = mix(colour, lit, cover * 0.8);
    }
    return colour;
}

// Height fog, thickest at the water: the optical depth along the ray to distance t.
float FogDepth(vec3 ro, vec3 rd, float t)
{
    float density = 0.01 + 0.3 * fog * fog;
    float falloff = 1.1 / max(gHeight, 0.3);
    float k = density * exp(-(ro.y - gWater) * falloff);
    float a = rd.y * falloff;
    return abs(a) < 1e-4 ? k * t : k * (1.0 - exp(-t * a)) / a;
}

// Where the fog has hidden everything (optical depth 5), so rays can stop early.
float FogFar(vec3 ro, vec3 rd)
{
    float density = 0.01 + 0.3 * fog * fog;
    float falloff = 1.1 / max(gHeight, 0.3);
    float k = density * exp(-(ro.y - gWater) * falloff);
    float a = rd.y * falloff;
    if (abs(a) < 1e-4)
        return min(kFar, 5.0 / k);
    float x = 5.0 * a / k;
    return x >= 1.0 ? kFar : min(kFar, -log(1.0 - x) / a);
}

vec3 Fog(vec3 colour, vec3 ro, vec3 rd, float t, vec3 sun)
{
    float amount = 1.0 - exp(-FogDepth(ro, rd, t));
    vec3 glow = mix(Haze(sun), SunColour(sun) * 0.6, pow(max(dot(rd, sun), 0.0), 8.0));
    return mix(colour, glow, amount);
}

float Shadow(vec3 p, vec3 sun)
{
    float light = 1.0;
    float t = 0.03;
    for (int i = 0; i < 16; i++)
    {
        vec3 q = p + sun * t;
        float h = q.y - Ground(q.xz, 3.0);
        light = min(light, 10.0 * h / t);
        if (light < 0.01 || q.y > gHeight * 1.7)
            break;
        t += clamp(h, 0.05, 0.8);
    }
    return clamp(light, 0.0, 1.0);
}

vec3 Terrain(vec3 p, float t, vec3 sun)
{
    float lod = Lod(t) + 0.5;
    float e = 0.0015 + 0.0012 * t;
    float h = Ground(p.xz, lod);
    vec3 n = normalize(vec3(h - Ground(p.xz + vec2(e, 0.0), lod), e, h - Ground(p.xz + vec2(0.0, e), lod)));
    float rise = clamp((p.y - gWater) / max(gHeight, 0.01), 0.0, 1.0);
    float strata = 0.5 + 0.35 * Noised(p.xz, 1.0, 20u).x + 0.15 * Noised(p.xz, 4.0, 21u).x;
    vec3 rock = mix(vec3(0.3, 0.15, 0.1), vec3(0.56, 0.4, 0.28), strata);
    vec3 meadow = mix(vec3(0.24, 0.29, 0.12), vec3(0.58, 0.47, 0.3), rise) * (0.75 + 0.5 * strata);
    vec3 albedo = mix(rock, meadow, smoothstep(0.8, 0.95, n.y));
    float snow = smoothstep(0.55, 0.75, rise + 0.25 * n.y) * smoothstep(0.6, 0.8, n.y);
    albedo = mix(albedo, vec3(0.95, 0.95, 1.0), snow);
    vec3 sunColour = SunColour(sun);
    float diffuse = clamp(dot(n, sun), 0.0, 1.0);
    if (diffuse > 0.0)
        diffuse *= Shadow(p + n * 0.01, sun);
    float sky = 0.5 + 0.5 * n.y;
    float bounce = clamp(dot(n, normalize(vec3(-sun.x, 0.0, -sun.z))), 0.0, 1.0) * clamp(1.0 - p.y, 0.0, 1.0);
    vec3 light = sunColour * diffuse * 1.3 + Haze(sun) * sky * 0.38 + sunColour * bounce * 0.08;
    return albedo * light;
}

vec3 Water(vec3 p, vec3 rd, float t, vec3 sun)
{
    vec3 ripple = Noised(p.xz, 8.0, 77u) * exp(-t * 0.25);
    vec3 n = normalize(vec3(-ripple.y * 0.02, 1.0, -ripple.z * 0.02));
    vec3 r = reflect(rd, n);
    float fresnel = 0.03 + 0.97 * pow(1.0 - max(dot(-rd, n), 0.0), 5.0);
    vec3 deep = vec3(0.04, 0.1, 0.13);
    // The shore is shallow and dark, out in the water reflects the sky.
    float depth = clamp((gWater - Ground(p.xz, 4.0)) / max(gWater, 0.01), 0.0, 1.0);
    vec3 reflected = Sky(p, r, sun) * mix(0.35, 1.0, depth);
    return mix(deep, reflected, fresnel);
}

vec3 Tonemap(vec3 x)
{
    x *= 0.75;
    x = (x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14);
    return pow(clamp(x, 0.0, 1.0), vec3(1.0 / 2.2));
}

vec4 Picture()
{
    vec4 state = texelFetch(travel, ivec2(0), 0);
    Setup(state);
    float z = state.g;
    vec3 sun = SunDirection();

    // The camera rides the valley's centre line, banking into its curves.
    float lift = 0.07 + 1.1 * cameraHeight * cameraHeight + 0.1 * cameraHeight;
    vec3 ro = vec3(Path(z), state.b + lift, z);
    vec3 target = vec3(Path(z + 2.5), state.b + lift * 0.6 - 0.05, z + 2.5);
    float curve = Path(z + 1.0) - 2.0 * Path(z) + Path(z - 1.0);
    float roll = clamp(-curve * 0.45, -0.3, 0.3);
    vec3 forward = normalize(target - ro);
    vec3 right = normalize(cross(vec3(sin(roll), cos(roll), 0.0), forward));
    vec3 up = cross(forward, right);
    vec2 uv = (gl_FragCoord.xy - 0.5 * RENDERSIZE) / RENDERSIZE.y;
    vec3 rd = normalize(uv.x * right + uv.y * up + 1.4 * forward);

    // March the heightfield until the ground, the water or the fog stops the ray.
    float far = FogFar(ro, rd);
    float water = rd.y < 0.0 ? (gWater - ro.y) / rd.y : kFar * 2.0;
    float end = min(far, water);
    float top = gHeight * 1.7;
    float t = 0.02;
    float previousT = t;
    float previousH = 1.0;
    bool hit = false;
    for (int i = 0; i < 180; i++)
    {
        vec3 p = ro + rd * t;
        float h = p.y - Ground(p.xz, max(Lod(t) - 2.5, 3.0));
        if (h < 0.0006 * t)
        {
            // Between the last two samples, where the ray crossed the ground.
            t = previousT + (t - previousT) * previousH / max(previousH - h, 1e-5);
            hit = true;
            break;
        }
        // Past the end, or above the highest peak and climbing: nothing more to hit.
        if (t > end || (p.y > top && rd.y >= 0.0))
            break;
        previousT = t;
        previousH = h;
        t += max(h * (0.6 + 0.015 * t), 0.003 * t + 0.002);
    }

    vec3 colour;
    if (hit && t < end)
        colour = Fog(Terrain(ro + rd * t, t, sun), ro, rd, t, sun);
    else if (water < far)
        colour = Fog(Water(ro + rd * water, rd, water, sun), ro, rd, water, sun);
    else
        colour = Fog(Sky(ro, rd, sun), ro, rd, far, sun);

    vec2 q = gl_FragCoord.xy / RENDERSIZE;
    colour *= 0.75 + 0.25 * pow(16.0 * q.x * q.y * (1.0 - q.x) * (1.0 - q.y), 0.2);
    return vec4(Tonemap(colour), 1.0);
}

void main()
{
    gl_FragColor = PASSINDEX == 0 ? Travel() : Picture();
}
