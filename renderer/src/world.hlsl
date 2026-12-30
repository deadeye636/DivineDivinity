// The world in HD, its light and effects, and the interface. build.ps1 translates each function that hd_world.cpp names as world_code::...
cbuffer Constants : register(b0) {
    float2 scale, offset;       // world pixels to clip space
    float2 worldSize;
    float factor, detail;       // output pixels per world pixel, strength of the detail
    float2 outputOffset;
    float view, glow;           // view: hd_view of the settings, glow: strength
    float softness;             // of shadows
    float clock;                // seconds
    float2 camera;              // place of the picture in the world, repeats after 8192
    float4 weather;             // strength of the fog, amount of rain, strength of the drops, 1 if the hero is indoors
    float4 extra;               // strength of the movement of water, of the relief
    float4 mood;                // colour of the time of day
};
cbuffer Figure : register(b1) {
    int4 layerPlace[5];         // left, top in world pixels, width, height of the layer in texels of the step; none if 0
    int perPixel, figureStep;   // texels per world pixel in this step, number of the step
};
Texture2D image : register(t0);
Texture2D drawn : register(t1);
Texture2D<float4> drawnIds : register(t2);  // number of the item, its kind, height above the floor
Texture2D layers[5] : register(t3);
Texture2D lightLit : register(t8);      // results of lightPixel
Texture2D lightPlain : register(t9);
Texture2D lightAdded : register(t10);
Texture2D airLight : register(t11);     // result of airPixel, an eighth as large as the world
SamplerState nearest : register(s0);
SamplerState smooth : register(s1);
SamplerState repeated : register(s2);

struct Instance {
    float4 place : PLACE;       // left, top, right, bottom in world pixels
    float4 area : AREA;         // the same corners in the texture
    float2 size : SIZE;         // of the texture
    float opacity : OPACITY;
    float id : ID;
    float kind : KIND;          // 0 plain, 1 lamp, 2 unknown
    float2 shift : SHIFT;       // away from the place where the original drew it
    float rise : RISE;          // height of the lower edge above the floor, -1 - height for things that lie flat, so -1 for the floor
};
struct Varying {
    float4 position : SV_Position;
    float2 at : TEXCOORD;
    float2 inside : INSIDE;     // world pixels from the left and top edge
    nointerpolation float2 extent : EXTENT;
    nointerpolation float2 size : SIZE;
    nointerpolation float opacity : OPACITY;
    nointerpolation float id : ID;
    nointerpolation float kind : KIND;
    nointerpolation float rise : RISE;
    nointerpolation float2 shift : SHIFT;
};
Varying itemVertex(Instance i, uint corner : SV_VertexID) {
    float2 part = float2(corner & 1, corner >> 1);
    Varying v;
    v.position = float4(lerp(i.place.xy, i.place.zw, part) * scale + offset, 0, 1);
    v.at = lerp(i.area.xy, i.area.zw, part);
    v.extent = i.place.zw - i.place.xy;
    v.inside = part * v.extent;
    v.size = i.size;
    v.opacity = i.opacity;
    v.id = i.id;
    v.kind = i.kind;
    v.rise = i.rise;
    v.shift = i.shift;
    return v;
}
// Colours are multiplied by their opacity. The id only counts where the item covers at least half of the pixel.
struct Output { float4 colour : SV_Target0; float4 id : SV_Target1; };
Output finish(float4 colour, Varying v) {
    Output o;
    o.colour = colour * v.opacity;
    o.id = float4(v.id, v.kind, v.rise < 0 ? -1 - v.rise : v.rise + v.extent.y - v.inside.y, colour.a >= 0.5);
    return o;
}
float4 spline(float t) {    // weights of four pixels, smooth and never negative
    float s = 1 - t;
    return float4(s * s * s, 3 * t * t * t - 6 * t * t + 4, 3 * s * s * s - 6 * s * s + 4, t * t * t) / 6;
}
float4 cubic(float t) {     // weights of four pixels, the same curve as in tools/textures (a = -0.5)
    float t2 = t * t, t3 = t2 * t;
    return float4(-0.5 * t3 + t2 - 0.5 * t, 1.5 * t3 - 2.5 * t2 + 1, -1.5 * t3 + 2 * t2 + 0.5 * t, 0.5 * t3 - 0.5 * t2);
}
// A colour with the light of the original. Light is taken from pixels showing the same thing, otherwise the shadow behind a figure
// would lie on its outline. The factor comes from sums, because a single dark pixel says little about the light. What is added, such as
// spells and texts, gets sharper weights than the light: with those of the light, texts would blur. No pixel gets brighter than those of the same thing.
float3 lighted(float3 colour, float id, float2 position) {
    float2 at = (position - outputOffset) / factor - 0.5;
    int2 base = floor(at);
    float2 part = at - base;
    float4 wx = spline(part.x), wy = spline(part.y), cx = cubic(part.x), cy = cubic(part.y);
    float3 lit = 0, plain = 0, anyLit = 0, anyPlain = 0, added = 0, anyAdded = 0, most = 0;
    float addedWeight = 0;
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x) {
            int3 from = int3(clamp(base + int2(x - 1, y - 1), 0, int2(worldSize) - 1), 0);
            float4 a = lightAdded.Load(from);
            float3 l = lightLit.Load(from).rgb, p = lightPlain.Load(from).rgb;
            bool same = abs(a.a - id) < 0.5;
            float w = wx[x] * wy[y], c = cx[x] * cy[y];
            anyLit += l * w;
            anyPlain += p * w;
            anyAdded += a.rgb * c;
            if (!same) continue;
            most = max(most, a.rgb);
            lit += l * w;
            plain += p * w;
            added += a.rgb * c;
            addedWeight += c;
        }
    // Hardly any pixel of the same thing nearby, or all of them black: the surroundings have to do.
    static const float enough = 0.5 / 255;
    float3 light = plain > enough ? lit / max(plain, enough) : anyPlain > enough ? anyLit / max(anyPlain, enough) : 1;
    added = max(addedWeight > 0.02 ? min(added / addedWeight, most) : anyAdded, 0);
    if (view == 1) return colour;
    if (view == 2) return light;
    if (view == 3) return added;
    return saturate(colour * light + added);
}
// Lamps light the side that faces them. How high a surface is follows from its picture: bright is high. `across`, `down`: how the picture
// changes over two pixels of the output. Only coloured light has a direction, daylight comes from everywhere.
float relief(float across, float down, float2 position) {
    [branch] if (extra.y <= 0) return 1;
    float2 at = (position - outputOffset) / factor / worldSize, aside = 14 / worldSize;
    float3 left = airLight.SampleLevel(smooth, at - float2(aside.x, 0), 0).rgb, right = airLight.SampleLevel(smooth, at + float2(aside.x, 0), 0).rgb;
    float3 above = airLight.SampleLevel(smooth, at - float2(0, aside.y), 0).rgb, below = airLight.SampleLevel(smooth, at + float2(0, aside.y), 0).rgb;
    float2 towards = float2(max(right.r, right.g) - right.b - max(left.r, left.g) + left.b, max(below.r, below.g) - below.b - max(above.r, above.g) + above.b);
    float strength = length(towards);
    [branch] if (strength < 0.004) return 1;
    float3 own = airLight.SampleLevel(smooth, at, 0).rgb;
    towards *= min(strength * 9, 1) / strength * smoothstep(0.04, 0.22, max(own.r, own.g) - own.b);
    return 1 + clamp(-dot(float2(across, down), towards) * 3.2 * extra.y, -0.35, 0.5);
}
float brightness(float3 colour) { return dot(colour, float3(0.35, 0.55, 0.1)); }
float relief(Varying v) {
    float2 x = ddx(v.at), y = ddy(v.at);
    [branch] if (extra.y <= 0 || v.kind == 1) return 1;     // flames are light themselves
    return relief(brightness(image.SampleLevel(smooth, v.at + x, 1).rgb) - brightness(image.SampleLevel(smooth, v.at - x, 1).rgb),
                  brightness(image.SampleLevel(smooth, v.at + y, 1).rgb) - brightness(image.SampleLevel(smooth, v.at - y, 1).rgb), v.position.xy - v.shift * factor);
}
// Every item gets its light before it is blended: soft outlines show what is behind them, and that may lie in a shadow.
float4 lightedItem(float4 colour, Varying v) {
    float depth = relief(v);
    [branch] if (colour.a < 1.0 / 512) return 0;
    return float4(lighted(saturate(colour.rgb / colour.a * depth), v.id, v.position.xy - v.shift * factor), 1) * colour.a * v.opacity;
}
// A line of light: `at` is the place from its start, `size` leads to its end, `shift` and `kind` are half the width at both, `opacity`
// its colour. It fades in and out over its ends so that the pieces of a flash are as bright where they meet as elsewhere.
float3 lineColour(Varying v) {
    float reach = max(length(v.size), 0.001), wide = v.kind;
    float2 along = v.size / reach;
    float t = dot(v.at, along), away = abs(v.at.x * along.y - v.at.y * along.x);
    float here = lerp(v.shift.x, wide, saturate(t / reach));
    // The original measures the width level or upright, whatever the direction of the line. On average that makes it thinner.
    uint c = uint(v.opacity);
    return float3((c >> 11) / 31.0, (c >> 5 & 63) / 63.0, (c & 31) / 31.0) *
           (saturate(1 - away / (0.85 * here)) * here / max(here - 1, 1) * saturate((t + wide) / (2 * wide)) * saturate((reach + wide - t) / (2 * wide)));
}
float4 linePixel(Varying v) : SV_Target { return float4(lineColour(v), 0); }
// Its share of the light around it, by the same rules as glowing(). t1: world of the original, t2: ids; half as large here.
float4 lineGlow(Varying v) : SV_Target {
    int3 at = int3(int2(v.position.xy) * 2, 0);
    if (drawnIds.Load(at).r > v.id) return 0;     // something stands in front of it
    float3 c = lineColour(v), whole = saturate(drawn.Load(at).rgb + c);
    float high = max(whole.r, max(whole.g, whole.b)), low = min(whole.r, min(whole.g, whole.b));
    return float4(c * smoothstep(0.6, 0.95, high) * smoothstep(0.35, 0.65, (high - low) / max(high, 0.01)) * smoothstep(0.2, 0.45, max(whole.g, whole.b) / max(whole.r, 0.01)), 0);
}
Output originalPixel(Varying v) { return finish(image.Sample(nearest, v.at), v); }

// Pixels keep a flat centre and blend only over the width of one output pixel, as in the presenter.
float4 sharpPixel(Varying v) : SV_Target {
    float2 pixel = v.at * v.size;
    float2 base = floor(pixel - 0.5) + 0.5;
    float2 blend = saturate((pixel - base - 0.5) * max(factor, 1) + 0.5);
    return lightedItem(image.SampleLevel(smooth, (base + blend) / v.size, 0), v);
}
float4 hdPixel(Varying v) : SV_Target {
    float4 colour = image.Sample(smooth, v.at);
    colour.rgb = lerp(image.SampleLevel(smooth, v.at, 2).rgb, colour.rgb, detail) * colour.a;
    return lightedItem(colour, v);
}
// The same for figures, whose colours are multiplied by their opacity already.
float4 figurePixel(Varying v) : SV_Target {
    float4 colour = image.Sample(smooth, v.at), soft = image.SampleLevel(smooth, v.at, 2);
    colour.rgb = lerp(soft.rgb * (colour.a / max(soft.a, 1.0 / 255)), colour.rgb, detail);
    return lightedItem(min(colour, colour.a), v);
}
// Stacks the layers of a figure, the first one at the bottom. t0 is the figure of the original.
float4 stackPixel(float4 position : SV_Position) : SV_Target {
    int2 at = int2(position.xy);
    float4 sum = 0;
    [unroll] for (int i = 0; i < 5; ++i) {
        int2 inside = at - layerPlace[i].xy * perPixel;
        if (all(inside >= 0) && all(inside < layerPlace[i].zw)) {
            float4 c = layers[i].Load(int3(inside, figureStep));
            sum = float4(c.rgb * c.a, c.a) + sum * (1 - c.a);
        }
    }
    // Where two layers meet, both outlines are soft and the background would show through. The original knows what is solid.
    float solid = 1;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x) solid = min(solid, image.Load(int3(at / perPixel + int2(x, y), 0)).a);
    return solid == 1 && sum.a > 0 ? sum / sum.a : sum;
}
// What the model added to the floor. A piece reaches two world pixels beyond its tile, so neighbours overlap by four there and are
// faded into each other.
float4 floorDetail(Varying v) : SV_Target {
    float2 ramp = saturate(min(v.inside, v.extent - v.inside) / 4);
    return float4((image.Sample(smooth, v.at).rgb * 255 - 128) / 255 * ramp.x * ramp.y * detail, 0);
}

float4 wholeVertex(uint id : SV_VertexID) : SV_Position {
    return float4(float2((id << 1) & 2, id & 2) * float2(2, -2) + float2(-1, 1), 0, 1);
}
// The floor of the original, enlarged smoothly.
float4 floorPixel(float4 position : SV_Position) : SV_Target {
    float2 at = (position.xy - outputOffset) / factor - 0.5;
    int2 base = floor(at);
    float4 wx = cubic(at.x - base.x), wy = cubic(at.y - base.y);
    float3 sum = 0;
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x)
            sum += image.Load(int3(clamp(base + int2(x - 1, y - 1), 0, int2(worldSize) - 1), 0)).rgb * wx[x] * wy[y];
    return float4(saturate(sum), 1);
}
// The light of the floor alone: what else is in front of it becomes zero. This can be read filtered, with a quarter of the accesses
// `lighted` needs.
struct FloorLight { float4 lit : SV_Target0; float4 plain : SV_Target1; };
FloorLight floorLightPixel(float4 position : SV_Position) {
    int3 at = int3(position.xy, 0);
    float isFloor = lightAdded.Load(at).a < 0.5;
    FloorLight o;
    o.lit = float4(lightLit.Load(at).rgb * isFloor, 0);
    o.plain = float4(lightPlain.Load(at).rgb * isFloor, 0);
    return o;
}
// --- soft shadows: sharp where a thing stands, softer the higher the part is that throws the shadow.

struct ShadowVarying { float4 position : SV_Position; float2 at : TEXCOORD; float height : HEIGHT; };
// opacity: how far the upper edge is moved to the right, id: height of the upper edge above the floor, kind: of the lower one
ShadowVarying shadowVertex(Instance i, uint corner : SV_VertexID) {
    float2 part = float2(corner & 1, corner >> 1), place = lerp(i.place.xy, i.place.zw, part);
    place.x += i.opacity * (1 - part.y);
    ShadowVarying v;
    v.position = float4(place * scale + offset, 0, 1);
    v.at = lerp(i.area.xy, i.area.zw, part);
    v.height = lerp(i.id, i.kind, part.y);
    return v;
}
float2 shadowPixel(ShadowVarying v) : SV_Target {
    clip(image.SampleLevel(nearest, v.at, 0).a - 0.5);
    return float2(v.height, 1);
}
// Around each shadow: sums of the height and of the pixels in shadow (t0), first across, then down. offset: direction
float2 shadowNear(float4 position : SV_Position) : SV_Target {
    int2 at = int2(position.xy), last = int2(worldSize) - 1;
    float2 sum = 0;
    for (int i = -8; i <= 8; ++i) {
        float2 c = image.Load(int3(clamp(at + i * int2(offset), 0, last), 0)).rg;
        sum += float2(c.r * c.g, c.g) * exp(-i * i / 24.0);
    }
    return offset.y ? sum : float2(sum.r / max(sum.g, 1e-4), sum.g);
}
// The light of the floor (t3, t4), averaged over a disc whose size follows from the height. t0: result of shadowNear
FloorLight softShadowPixel(float4 position : SV_Position) {
    int3 pixel = int3(position.xy, 0);
    float2 near = image.Load(pixel).rg;
    FloorLight o;
    o.lit = layers[0].Load(pixel);
    o.plain = layers[1].Load(pixel);
    float radius = near.g > 0.01 ? min(near.r / max(near.g, 1e-4) * 0.1 * softness, 9) : 0;
    [branch] if (radius < 0.4) return o;
    float3 lit = 0, plain = 0;
    static const int taps = 40;
    for (int i = 0; i < taps; ++i) {
        float part = (i + 0.5) / taps, angle = i * 2.39996;
        float2 at = (position.xy + radius * sqrt(part) * float2(cos(angle), sin(angle))) / worldSize;
        float weight = 1 - 0.75 * part;
        lit += layers[0].SampleLevel(smooth, at, 0).rgb * weight;
        plain += layers[1].SampleLevel(smooth, at, 0).rgb * weight;
    }
    float whole = taps * (1 - 0.75 * 0.5);
    o.lit = float4(lit / whole, 0);
    o.plain = float4(plain / whole, 0);
    return o;
}
// --- flicker: the light around a lamp breathes and wanders a little, every lamp at its own pace. Shadows stay where they are: tried
// out, a shadow that sways looks restless and wrong.

// One lamp. opacity: brighter or darker. Lamps are added up.
float flickerPixel(Varying v) : SV_Target {
    float2 from = v.at * 2 - 1;
    float share = saturate(1 - dot(from, from));
    return v.opacity * share * share;
}
// Only light that comes from lamps may change, and that is coloured. Daylight is white. t0: result of flickerPixel
float flickerGain(float4 position : SV_Position) : SV_Target {
    int2 at = int2(position.xy) * 2, last = int2(worldSize) - 1;
    float3 lit = 0, plain = 0;
    for (int y = -6; y <= 6; y += 3)
        for (int x = -6; x <= 6; x += 3) {
            int3 from = int3(clamp(at + int2(x, y), 0, last), 0);
            lit += lightLit.Load(from).rgb;
            plain += lightPlain.Load(from).rgb;
        }
    float3 light = lit / max(plain, 0.05);
    float coloured = max(light.r, max(light.g, light.b)) - min(light.r, min(light.g, light.b));
    return image.Load(int3(position.xy, 0)).r * smoothstep(0.03, 0.25, coloured);
}
// Applied to the finished world. t0: result of flickerGain
struct Glow { float4 light : SV_Target0; float4 gain : SV_Target1; };
Glow flickerApply(float4 position : SV_Position) {
    float2 at = (position.xy - outputOffset) / factor / worldSize;
    Glow o;
    o.light = 0;
    o.gain = float4(max(1 + image.SampleLevel(smooth, at, 0).rrr, 0), 1);
    return o;
}
// --- fog: lies in a layer over the floor, so it hides the feet of a thing more than its head.

// The light in the air, for a picture an eighth as large as the world.
float3 airPixel(float4 position : SV_Position) : SV_Target {
    float2 at = position.xy * 8;
    // As bright as its surroundings. Bright places count more, so that shadows on the floor leave no holes, but the dark of unexplored
    // land stays dark.
    float3 sum = 0, here = 0;
    float weights = 0.001, weightHere = 0;
    for (int y = -2; y <= 2; ++y)
        for (int x = -2; x <= 2; ++x) {
            float2 from = (at + float2(x, y) * 18) / worldSize;
            float3 lit = lightLit.SampleLevel(smooth, from, 0).rgb, plain = lightPlain.SampleLevel(smooth, from, 0).rgb;
            if (dot(plain, 1) < 0.03) continue;
            float3 light = min(lit / max(plain, 0.01), 1);
            float weight = dot(light, light);
            sum += light * weight;
            weights += weight;
        }
    for (int down = -1; down <= 1; ++down)
        for (int across = -1; across <= 1; ++across) {
            float2 from = (at + float2(across, down) * 5) / worldSize;
            here += lightLit.SampleLevel(smooth, from, 0).rgb;
            weightHere += dot(lightPlain.SampleLevel(smooth, from, 0).rgb, 1);
        }
    return sum / weights * saturate(dot(here, 1) / max(weightHere, 0.02) * 5 - 0.25);
}
// Water with everything it mirrors. Only the dark surface moves, not the grass in it or what stands there. t0: result of originalPixel
// (ids), t1: noise that repeats, t3: 1 for tiles with water, t4: result of airPixel, t5: the world so far, t6: floor without light
float4 waterPixel(float4 position : SV_Position) : SV_Target {
    float2 at = (position.xy - outputOffset) / factor;
    [branch] if (layers[0].Load(int3(floor((at + fmod(camera, 64)) / 64) + 1, 0)).r < 0.5) return 0;
    float bright = 0;
    for (int i = 0; i < 5; ++i) {
        float2 aside = float2(i == 1 ? 2.5 : i == 2 ? -2.5 : 0, i == 3 ? 2.5 : i == 4 ? -2.5 : 0);
        bright += dot(layers[3].SampleLevel(smooth, (at + aside) / worldSize, 0).rgb, float3(0.3, 0.6, 0.1)) / 5;
    }
    float wet = (1 - smoothstep(0.125, 0.165, bright)) * smoothstep(0.02, 0.05, bright) * saturate(1 - image.SampleLevel(smooth, at / worldSize, 0).b);
    [branch] if (wet <= 0) return 0;
    float2 world = (at + camera) / 8192;
    float slow = drawn.SampleLevel(repeated, world * float2(23, 41) + clock * float2(0.010, 0.0065), 0).r;
    float quick = drawn.SampleLevel(repeated, world * float2(37, 74) + clock * float2(-0.0145, 0.012) + slow * 0.08, 0).r;
    float2 size;
    layers[2].GetDimensions(size.x, size.y);
    float2 push = (float2(slow, quick) - 0.5) * float2(9, 5) * min(extra.x, 1.5);
    push *= 1 - saturate(image.SampleLevel(smooth, (at + push) / worldSize, 0).b);  // nothing from things that stand there
    float3 colour = layers[2].SampleLevel(smooth, (position.xy + push * factor) / size, 0).rgb;
    // Light on the waves: flat streaks that come and go.
    float streaks = drawn.SampleLevel(repeated, world * float2(17, 95) + push * 0.004 + clock * float2(0.004, 0.0105), 0).r *
                    drawn.SampleLevel(repeated, world * float2(29, 131) - push * 0.003 + clock * float2(-0.006, 0.0165), 0).r;
    float glint = (smoothstep(0.30, 0.60, streaks) * 0.11 + (slow - 0.35) * 0.05) * extra.x;
    colour += max(glint, 0) * float3(0.70, 0.90, 1.0) * layers[1].SampleLevel(smooth, at / worldSize, 0).rgb;
    return float4(colour, 1) * wet;
}
// t0: result of originalPixel (ids), t1: noise that repeats, t3: density at the corners of the tiles, t4: result of airPixel
float4 fogPixel(float4 position : SV_Position) : SV_Target {
    float2 at = (position.xy - outputOffset) / factor;
    float height = image.SampleLevel(smooth, at / worldSize, 0).b;
    float2 place = at + float2(0, height);      // where the thing stands
    float2 tile = (place + fmod(camera, 64)) / 64, base = floor(tile), part = tile - base;
    uint columns, rows;
    layers[0].GetDimensions(columns, rows);
    int2 last = int2(columns, rows) - 1;
    part = part * part * (3 - 2 * part);
    float density = lerp(lerp(layers[0].Load(int3(clamp(base, 0, last), 0)).r, layers[0].Load(int3(clamp(base + float2(1, 0), 0, last), 0)).r, part.x),
                         lerp(layers[0].Load(int3(clamp(base + float2(0, 1), 0, last), 0)).r, layers[0].Load(int3(clamp(base + 1, 0, last), 0)).r, part.x), part.y);
    [branch] if (density < 0.004) return 0;
    float2 world = (place + camera) / 8192;
    float slow = drawn.SampleLevel(repeated, world * float2(20, 34) + clock * float2(-0.006, 0.008), 0).r;
    float cloud = drawn.SampleLevel(repeated, world * float2(11, 19) + (slow - 0.5) * 0.16 + clock * float2(0.011, 0.003), 0).r;
    cloud = saturate(cloud * 0.7 + slow * 0.3);
    float top = lerp(30, 130, cloud);
    float filled = saturate(1 - height / top);
    float opacity = saturate(density * lerp(0.4, 1, smoothstep(0.25, 0.75, cloud))) * filled * min(weather.x * 1.6, 1);
    float3 light = layers[1].SampleLevel(smooth, at / worldSize, 0).rgb;
    return float4(light * float3(0.64, 0.65, 0.66), 1) * opacity;
}
// --- rain: streaks in front of everything, and rings where drops reach the floor.

float random(float2 p) {
    float3 q = frac(p.xyx * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return frac((q.x + q.y) * q.z);
}
// One layer of drops, `near` from 0 to 1. More rain comes at a steeper angle.
float drops(float2 world, float near, float seconds) {
    float amount = weather.y, width = lerp(8, 15, near), stretch = lerp(150, 290, near);
    float across = (world.x + world.y * lerp(0.10, 0.24, amount)) / width, column = floor(across);
    float own = random(float2(column, near * 7 + 1));
    float down = (world.y - seconds * lerp(800, 1250, near) * (0.9 + 0.2 * own)) / stretch + own * 17, row = floor(down);
    float chance = random(float2(column * 1.7 + near * 31, row));
    [branch] if (chance > 0.12 + 0.6 * amount) return 0;
    float aside = abs(across - column - 0.5 + (chance - 0.35) * 0.8) * width;
    float along = (down - row) / 0.2;
    float thick = lerp(0.3, 0.55, near), soft = max(0.5 / factor, 0.25);
    return saturate((thick + soft - aside) / (2 * soft)) * saturate(along) * step(along, 1) * lerp(0.35, 0.8, near);
}
float rings(float2 world, float seconds) {
    float sum = 0;
    for (int i = 0; i < 2; ++i) {
        float2 size = float2(38, 24), cell = floor(world / size + i * 0.5);
        float beat = seconds * 1.7 + random(cell + i * 91) * 9, turn = floor(beat), age = beat - turn;
        if (random(cell + turn * 3.7 + i * 17) > 0.15 + 0.8 * weather.y) continue;
        float2 centre = (cell - i * 0.5 + 0.25 + 0.5 * float2(random(cell + turn), random(cell - turn * 1.3))) * size;
        float distance = length((world - centre) * float2(1, 1.8));
        sum += saturate(1 - abs(distance - 0.6 - age * 6) * 0.9) * (1 - age);
    }
    return sum;
}
// The colour of the time of day, less where lamps shine. t4: result of airPixel
Glow moodPixel(float4 position : SV_Position) {
    float3 air = layers[1].SampleLevel(smooth, (position.xy - outputOffset) / factor / worldSize, 0).rgb;
    float lamps = smoothstep(0.12, 0.45, max(air.r, air.g) - air.b);
    Glow o;
    o.light = 0;
    o.gain = float4(lerp(mood.rgb, 1, lamps), 1);
    return o;
}
// Sparks above one fire. opacity: how many, id: number that differs from fire to fire
float4 sparkPixel(Varying v) : SV_Target {
    float3 sum = 0;
    float soft = max(0.5 / factor, 0.2);
    for (int i = 0; i < 9; ++i) {
        float own = random(float2(i * 7.3, v.id)), time = clock / lerp(1.3, 2.6, own) + own * 13, turn = floor(time), age = time - turn;
        float2 chance = float2(random(float2(turn, i + v.id)), random(float2(i + v.id * 1.7, turn + 5)));
        if (chance.x > v.opacity * 0.6) continue;
        float side = (chance.y - 0.5) * 16 * (1 + age) + sin(age * 7 + own * 40) * 5 * age + (own - 0.5) * 26 * age * age;
        float2 from = v.inside - float2(v.extent.x / 2 + side, v.extent.y - 10 - age * lerp(55, 130, chance.y));
        float distance = length(from), size = lerp(0.85, 0.3, age);
        float fade = saturate(age * 8) * (1 - age);
        sum += lerp(float3(1.0, 0.72, 0.28), float3(1.0, 0.26, 0.05), age) * fade * (saturate((size + soft - distance) / (2 * soft)) + 0.10 * exp(-distance * distance / 7));
    }
    return float4(sum, 0);
}
// t0: result of originalPixel (ids), t3: 1 where a tile lies indoors, t4: result of airPixel
float4 rainPixel(float4 position : SV_Position) : SV_Target {
    float2 at = (position.xy - outputOffset) / factor, world = at + camera;
    float seconds = fmod(clock, 100), open = 1;
    if (weather.w) {    // no roof is drawn over the hero
        float2 tile = (at + fmod(camera, 64)) / 64 - 0.5, base = floor(tile), part = tile - base;
        open = 1 - lerp(lerp(layers[0].Load(int3(base + 1, 0)).r, layers[0].Load(int3(base + int2(2, 1), 0)).r, part.x),
                        lerp(layers[0].Load(int3(base + int2(1, 2), 0)).r, layers[0].Load(int3(base + 2, 0)).r, part.x), part.y);
        open = smoothstep(0.4, 0.9, open);
    }
    float rain = drops(world, 0, seconds) + drops(world + 311, 0.5, seconds) + drops(world + 733, 1, seconds);
    float height = image.SampleLevel(smooth, at / worldSize, 0).b;
    if (height < 1) rain += rings(world, seconds) * 0.75;
    float opacity = saturate(rain * open * saturate(weather.y * 12) * weather.z);
    return float4(layers[1].SampleLevel(smooth, at / worldSize, 0).rgb * float3(0.80, 0.86, 0.92), 1) * opacity;
}
// The same weights as `spline`, with four filtered accesses instead of sixteen.
float3 splined(Texture2D from, float2 at) {
    float2 base = floor(at), part = at - base;
    float4 wx = spline(part.x), wy = spline(part.y);
    float2 low = float2(wx.x + wx.y, wy.x + wy.y), high = float2(wx.z + wx.w, wy.z + wy.w);
    float2 first = (base - 0.5 + float2(wx.y, wy.y) / low) / worldSize, second = (base + 1.5 + float2(wx.w, wy.w) / high) / worldSize;
    return (from.SampleLevel(smooth, first, 0).rgb * low.x + from.SampleLevel(smooth, float2(second.x, first.y), 0).rgb * high.x) * low.y +
           (from.SampleLevel(smooth, float2(first.x, second.y), 0).rgb * low.x + from.SampleLevel(smooth, second, 0).rgb * high.x) * high.y;
}
// Around a figure on its way: how far its shadow has to move back. size: the way
float4 warpPixel(Varying v) : SV_Target {
    float2 from = v.at * 2 - 1;
    float share = smoothstep(1, 0.6, length(from));
    return float4(v.size * share, 0, share);
}
// The floor with its additions (t0), with light. The same calculation as `lighted`. t3, t4: results of floorLightPixel, t5: of warpPixel
float4 groundPixel(float4 position : SV_Position) : SV_Target {
    float3 colour = saturate(image.Load(int3(position.xy, 0)).rgb);
    float2 at = (position.xy - outputOffset) / factor - 0.5;
    float2 moved = at - layers[2].SampleLevel(smooth, (at + 0.5) / worldSize, 0).rg;
    float3 lit = splined(layers[0], moved), plain = splined(layers[1], moved);
    static const float enough = 0.5 / 255;
    float3 light = 1;
    [branch] if (all(plain > enough)) {
        light = lit / plain;
    } else {    // covered or black: the surroundings have to do
        float3 anyLit = splined(lightLit, at), anyPlain = splined(lightPlain, at);
        light = plain > enough ? lit / max(plain, enough) : anyPlain > enough ? anyLit / max(anyPlain, enough) : 1;
    }
    float2 base = floor(at), first = base / worldSize, second = (base + 2) / worldSize;
    float3 added = lightAdded.SampleLevel(smooth, first, 0).rgb + lightAdded.SampleLevel(smooth, float2(second.x, first.y), 0).rgb +
                   lightAdded.SampleLevel(smooth, float2(first.x, second.y), 0).rgb + lightAdded.SampleLevel(smooth, second, 0).rgb;
    [branch] if (any(added > 0)) {  // the sixteen pixels around; mostly nothing is added there
        float4 cx = cubic(at.x - base.x), cy = cubic(at.y - base.y);
        float3 anyAdded = 0, most = 0;
        float weight = 0;
        added = 0;
        for (int y = 0; y < 4; ++y)
            for (int x = 0; x < 4; ++x) {
                float4 a = lightAdded.Load(int3(clamp(int2(base) + int2(x - 1, y - 1), 0, int2(worldSize) - 1), 0));
                float c = cx[x] * cy[y];
                anyAdded += a.rgb * c;
                if (a.a > 0.5) continue;
                added += a.rgb * c;
                weight += c;
                most = max(most, a.rgb);
            }
        added = max(weight > 0.02 ? min(added / weight, most) : anyAdded, 0);
    }
    if (view == 1) return float4(colour, 1);
    if (view == 2) return float4(light, 1);
    if (view == 3) return float4(added, 1);
    int3 here = int3(position.xy, 0);
    colour *= relief(brightness(image.Load(here + int3(1, 0, 0)).rgb) - brightness(image.Load(here - int3(1, 0, 0)).rgb),
                     brightness(image.Load(here + int3(0, 1, 0)).rgb) - brightness(image.Load(here - int3(0, 1, 0)).rgb), position.xy);
    return float4(saturate(colour * light + added), 1);
}
// Compares the original renderer (t0) with its images drawn without light (t1). Darker is light or shadow; `lighted` turns it
// into a factor. Brighter is something glowing or unknown on top, a difference.
struct Light { float4 lit : SV_Target0; float4 added : SV_Target1; };
Light lightPixel(float4 position : SV_Position) {
    int3 at = int3(position.xy, 0);
    float3 lit = image.Load(at).rgb, plain = drawn.Load(at).rgb;
    static const float close = 1.0 / 255;   // the 16-bit colours are expanded in two slightly different ways
    Light o;
    o.lit = float4(lit >= plain - close ? plain : lit, 1);
    o.added = float4(lit > plain + close ? lit - plain : 0, drawnIds.Load(at).r);
    return o;
}

// --- interface: no light, but colours multiplied by their opacity, because the world shows through.

float4 interfaceSharp(Varying v) : SV_Target {
    float2 pixel = v.at * v.size;
    float2 base = floor(pixel - 0.5) + 0.5;
    float2 blend = saturate((pixel - base - 0.5) * max(factor, 1) + 0.5);
    float4 colour = image.SampleLevel(smooth, (base + blend) / v.size, 0) * v.opacity;
    if (view == 4) colour.rgb = lerp(colour.rgb, float3(0, 1, 0) * colour.a, 0.6);
    return colour;
}
float4 interfaceHd(Varying v) : SV_Target {
    float4 colour = image.Sample(smooth, v.at);
    return float4(lerp(image.SampleLevel(smooth, v.at, 2).rgb, colour.rgb, detail) * colour.a, colour.a) * v.opacity;
}
float4 interfaceFigure(Varying v) : SV_Target {
    float4 colour = image.Sample(smooth, v.at), soft = image.SampleLevel(smooth, v.at, 2);
    colour.rgb = lerp(soft.rgb * (colour.a / max(soft.a, 1.0 / 255)), colour.rgb, detail);
    return min(colour, colour.a) * v.opacity;
}
// HD only where the original (t0) shows exactly what its images give (t1). Bars, tints and everything unknown stay as they are.
// t3: the images in HD, in the size of the output
float4 interfacePixel(float4 position : SV_Position) : SV_Target {
    float2 at = (position.xy - outputOffset) / factor - 0.5;
    int2 base = floor(at);
    float2 part = saturate((at - base - 0.5) * max(factor, 1) + 0.5);
    float4 hd = layers[0].Load(int3(position.xy, 0)), sum = 0;
    for (int y = 0; y < 2; ++y)
        for (int x = 0; x < 2; ++x) {
            int3 from = int3(clamp(base + int2(x, y), 0, int2(worldSize) - 1), 0);
            float4 shown = image.Load(from);
            bool same = all(abs(shown - drawn.Load(from)) < 2.5 / 255);
            if (view == 4 && !same) shown.rgb = lerp(shown.rgb, float3(1, 0, 1) * max(shown.a, 0.3), 0.6);
            sum += (same ? hd : shown) * (x ? part.x : 1 - part.x) * (y ? part.y : 1 - part.y);
        }
    return sum;
}

// --- glow: fire and magic light up what is around them. Everything happens in world pixels, so the zoom does not change it.

// The game knows its lamps, so everything bright on them glows. Its other objects and the floor glow only where something was
// drawn on top. What is left are spells and figures: fire and magic are bright and colourful. Texts are white, and what lies
// under the mouse is pure red, neither must glow. a: 1 for a lamp
float4 glowing(int3 at) {
    float3 c = image.Load(at).rgb, onTop = drawn.Load(at).rgb;
    float kind = drawnIds.Load(at).g;
    bool lamp = kind > 0.5 && kind < 1.5;
    if (lamp) c = max(c - onTop, 0);    // a text in front of a torch is no fire
    float high = max(c.r, max(c.g, c.b)), low = min(c.r, min(c.g, c.b));
    float colourful = smoothstep(0.35, 0.65, (high - low) / max(high, 0.01));
    float notRed = smoothstep(0.2, 0.45, max(c.g, c.b) / max(c.r, 0.01));
    if (lamp) return float4(c * smoothstep(0.5, 0.85, high) * notRed, 1);
    if (kind < 0.5) colourful *= smoothstep(0.1, 0.3, max(onTop.r, max(onTop.g, onTop.b)));
    return float4(c * smoothstep(0.6, 0.95, high) * colourful * notRed, 0);
}
float4 glowSource(float4 position : SV_Position) : SV_Target {  // t0: world of the original, t1: additions, t2: ids; half as large here
    int2 at = int2(position.xy) * 2, last = int2(worldSize) - 1;
    float3 sum = 0, around = 0;
    float lamp = 0;
    for (int y = -3; y < 5; ++y)
        for (int x = -3; x < 5; ++x) {
            float4 c = glowing(int3(clamp(at + int2(x, y), 0, last), 0));
            around += c.rgb;
            if (x >= 0 && x < 2 && y >= 0 && y < 2) {
                sum += c.rgb;
                lamp = max(lamp, c.a);
            }
        }
    // Single bright pixels are no light, a spell is a closed area. The flame of a candle is small, but known.
    around /= 64;
    return float4(sum / 4 * max(lamp, smoothstep(0.08, 0.25, max(around.r, max(around.g, around.b)))), 1);
}
// Flames change their picture many times a second, and their light would flash with them. So it follows slowly where light was
// before, and at once where there was none, as with a spell that flies. t0: light now, t1: kept from the last picture, t3: its
// wide glow. scale: how far the picture has moved since, offset.x: part of the way to go.
float4 glowCalm(float4 position : SV_Position) : SV_Target {
    float2 at = position.xy / worldSize, before = at + scale;
    float4 now = image.Load(int3(position.xy, 0));
    if (any(before < 0) || any(before > 1)) return now;
    float3 far = layers[0].SampleLevel(smooth, before, 0).rgb;
    float known = smoothstep(0.01, 0.05, max(far.r, max(far.g, far.b)));
    return lerp(now, drawn.SampleLevel(smooth, before, 0), known * (1 - offset.x));
}
float4 tent(float2 at, float2 texel) {      // of t0
    float4 sum = 4 * image.SampleLevel(smooth, at, 0);
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
            if (x || y) sum += (x && y ? 1 : 2) * image.SampleLevel(smooth, at + float2(x, y) * texel, 0);
    return sum / 16;
}
float4 glowStep(float4 position : SV_Position) : SV_Target {    // to the next smaller or larger picture
    float2 size, from;
    image.GetDimensions(from.x, from.y);
    size = worldSize;   // of the target here
    return tent(position.xy / size, 1 / from);
}
// Near the source some of its own light is added, further away it mostly brightens what is there. Darkness stays dark that way, and what is
// bright already, such as the flame itself, keeps its drawing. t3: world of the original.
Glow glowPixel(float4 position : SV_Position) {
    float2 at = (position.xy - outputOffset) / factor / worldSize;
    float3 near = image.SampleLevel(smooth, at, 0).rgb, far = drawn.SampleLevel(smooth, at, 0).rgb;
    float3 here = layers[0].SampleLevel(smooth, at, 0).rgb;
    float high = max(here.r, max(here.g, here.b));
    float room = 1 - 0.75 * smoothstep(0.45, 1, high), seen = smoothstep(0, 0.06, high);     // black is unexplored
    Glow o;
    o.light = float4(near * 0.4 * glow * room * seen, 0);
    o.gain = float4(1 + 1.7 * far * 30 / (1 + far * 30) * glow * room, 1);
    return o;
}
