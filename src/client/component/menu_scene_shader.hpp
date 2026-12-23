#pragma once

// Runs on the graphics card: the smoke, embers and light over the menu art.
namespace menu_scene {
inline constexpr const char SHADER[] = R"(
cbuffer scene : register(b0) {
  float4 mood_old;   // smoke, red, embers, light
  float4 mood_new;
  float2 size;
  float time;
  float fade;
  float detail;      // 0 still, 1 low, 2 high
  float passed;      // seconds in one step of the smoke
  float shown;       // the smoke settles before it is seen
  float unused;
};
Texture2D<float4> plate_old : register(t0);
Texture2D<float4> mask_old : register(t1);
Texture2D<float4> plate_new : register(t2);
Texture2D<float4> mask_new : register(t3);
Texture2D<float4> smoke_map : register(t4);
Texture2D<float4> air : register(t5);
SamplerState smooth_clamp : register(s0);

float4 corner(uint id : SV_VertexID) : SV_Position {
  return float4(id == 2 ? 3 : -1, id == 1 ? 3 : -1, 0, 1);
}

float hash(float3 p) {
  p = frac(p * float3(0.1031, 0.1030, 0.0973));
  p += dot(p, p.yxz + 33.33);
  return frac((p.x + p.y) * p.z);
}
float2 hash2(float2 p) {
  return float2(hash(float3(p, 7.3)), hash(float3(p, 19.7)));
}
float noise(float3 p) {
  float3 i = floor(p), f = frac(p);
  f = f * f * f * (f * (f * 6 - 15) + 10);
  float2 e = float2(0, 1);
  return lerp(
      lerp(lerp(hash(i), hash(i + e.yxx), f.x),
           lerp(hash(i + e.xyx), hash(i + e.yyx), f.x), f.y),
      lerp(lerp(hash(i + e.xxy), hash(i + e.yxy), f.x),
           lerp(hash(i + e.xyy), hash(i + e.yyy), f.x), f.y), f.z);
}
float cloud(float3 p, int octaves) {
  float sum = 0, scale = 0.5, total = 0;
  for (int i = 0; i < octaves; i++) {
    sum += scale * noise(p);
    total += scale;
    // Turned each time, so that no grid shows.
    p = float3(1.62 * p.x + 1.18 * p.y, 1.62 * p.y - 1.18 * p.x, p.z * 1.35) + 17.1;
    scale *= 0.5;
  }
  return sum / total;
}

// The smoke is a small simulation of real air: it carries itself along, swirls,
// and has to flow around instead of bunching up. Lengths are in screen heights.
// The smoke starts below the edge of the screen, already in full motion.
static const float SEEN = 0.86;
float2 aspect() { return float2(size.x / size.y, 1); }
float4 old_air(float2 uv) { return air.SampleLevel(smooth_clamp, uv, 0); }

// A breeze that keeps the air turning. It has no beginning and no end.
float2 breeze(float2 p, float t) {
  const float e = 0.08;
  float2 sum = 0;
  float strength = 1;
  for (int i = 0; i < 4; i++) {
    float n = noise(float3(p, t));
    sum += strength * float2(noise(float3(p.x, p.y + e, t)) - n, n - noise(float3(p.x + e, p.y, t))) / e;
    p = p * 2.2 + 11.7;
    t = t * 1.5 + 5;
    strength *= 0.70;
  }
  return sum;
}

float spin(float2 uv, float2 cell) {
  return (old_air(uv + float2(cell.x, 0)).y - old_air(uv - float2(cell.x, 0)).y) * 0.5 / (cell.x * aspect().x) -
         (old_air(uv + float2(0, cell.y)).x - old_air(uv - float2(0, cell.y)).x) * 0.5 / cell.y;
}

// x, y: how fast the air moves. z: pressure.
float4 flow(float4 position : SV_Position) : SV_Target {
  float2 uv = position.xy / size, cell = 1 / size, p = uv * aspect();
  float2 v = old_air(uv - old_air(uv).xy * passed / aspect()).xy;
  float2 wish = breeze(p * 2.6 + float2(time * 0.010, time * 0.035), time * 0.070) * 0.040;
  // A slow draught along the floor, each side its own way.
  wish.x += 0.012 * sin(time * 0.05 + p.x * 1.3);
  v += (wish - v) * (1 - exp(-passed * 0.55));
  float2 heat = smoke_map.SampleLevel(smooth_clamp, uv, 0).rg;
  v.y -= (heat.x * 0.028 + heat.y * 0.036) * passed;
  // Gives small eddies back what the coarse grid takes from them.
  float here = spin(uv, cell);
  float2 rise = float2(abs(spin(uv + float2(cell.x, 0), cell)) - abs(spin(uv - float2(cell.x, 0), cell)),
                       abs(spin(uv + float2(0, cell.y), cell)) - abs(spin(uv - float2(0, cell.y), cell)));
  rise /= length(rise) + 1e-4;
  v += float2(rise.y, -rise.x) * here * 0.0045 * passed * 4;
  v.y *= smoothstep(0, 0.06, 1 - uv.y);
  return float4(clamp(v, -0.4, 0.4), 0, 0);
}
float4 squeeze(float4 position : SV_Position) : SV_Target {
  int3 at = int3(position.xy, 0);
  int2 last = int2(size) - 1;
  float4 here = air.Load(at);
  float gap = 1 / size.y;
  here.w = (air.Load(int3(min(at.x + 1, last.x), at.y, 0)).x - air.Load(int3(max(at.x - 1, 0), at.y, 0)).x +
            air.Load(int3(at.x, min(at.y + 1, last.y), 0)).y - air.Load(int3(at.x, max(at.y - 1, 0), 0)).y) * 0.5 * gap;
  here.z = 0;
  return here;
}
float4 pressure(float4 position : SV_Position) : SV_Target {
  int3 at = int3(position.xy, 0);
  int2 last = int2(size) - 1;
  float4 here = air.Load(at);
  here.z = (air.Load(int3(min(at.x + 1, last.x), at.y, 0)).z + air.Load(int3(max(at.x - 1, 0), at.y, 0)).z +
            air.Load(int3(at.x, min(at.y + 1, last.y), 0)).z + air.Load(int3(at.x, max(at.y - 1, 0), 0)).z - here.w) * 0.25;
  return here;
}
float4 settle(float4 position : SV_Position) : SV_Target {
  int3 at = int3(position.xy, 0);
  int2 last = int2(size) - 1;
  float4 here = air.Load(at);
  here.xy -= 0.5 * size.y * float2(air.Load(int3(min(at.x + 1, last.x), at.y, 0)).z - air.Load(int3(max(at.x - 1, 0), at.y, 0)).z,
                                   air.Load(int3(at.x, min(at.y + 1, last.y), 0)).z - air.Load(int3(at.x, max(at.y - 1, 0), 0)).z);
  return float4(here.xy, 0, 0);
}

// Reads between the dots without softening them, or the smoke would melt away.
float4 keen(Texture2D<float4> from, float2 uv) {
  float2 full;
  from.GetDimensions(full.x, full.y);
  float2 p = uv * full - 0.5, i = floor(p), f = p - i;
  float2 a = f * (-0.5 + f * (1 - 0.5 * f)), b = 1 + f * f * (-2.5 + 1.5 * f);
  float2 c = f * (0.5 + f * (2 - 1.5 * f)), d = f * f * (-0.5 + 0.5 * f);
  float2 m = b + c, at = (i + 0.5 + c / m) / full, before = (i - 0.5) / full, after = (i + 2.5) / full;
  float4 sum = from.SampleLevel(smooth_clamp, at, 0) * m.x * m.y;
  sum += from.SampleLevel(smooth_clamp, float2(before.x, at.y), 0) * a.x * m.y;
  sum += from.SampleLevel(smooth_clamp, float2(after.x, at.y), 0) * d.x * m.y;
  sum += from.SampleLevel(smooth_clamp, float2(at.x, before.y), 0) * m.x * a.y;
  sum += from.SampleLevel(smooth_clamp, float2(at.x, after.y), 0) * m.x * d.y;
  return max(0, sum / (m.x * m.y + (a.x + d.x) * m.y + m.x * (a.y + d.y)));
}

// x: charcoal smoke, y: red smoke.
float4 smoke(float4 position : SV_Position) : SV_Target {
  float2 uv = position.xy / size, p = uv * aspect();
  float2 v = old_air(uv).xy;
  v = old_air(uv - v * passed * 0.5 / aspect()).xy;
  float2 from = uv - v * passed / aspect(), cell = 1 / size;
  // What comes in over the edge looks like what is there, not a smear of it.
  from = 1 - abs(1 - abs(from));
  float2 here = keen(smoke_map, from).rg;
  // Smoke spreads a little all the time, which is what keeps its edges soft.
  float2 near = (smoke_map.SampleLevel(smooth_clamp, from + float2(cell.x, cell.y) * 1.5, 0).rg +
                 smoke_map.SampleLevel(smooth_clamp, from + float2(-cell.x, cell.y) * 1.5, 0).rg +
                 smoke_map.SampleLevel(smooth_clamp, from + float2(cell.x, -cell.y) * 1.5, 0).rg +
                 smoke_map.SampleLevel(smooth_clamp, from - float2(cell.x, cell.y) * 1.5, 0).rg) / 4;
  here = lerp(here, near, 1 - exp(-passed * 0.9));
  // Rises from the floor and from both sides, in patches that come and go.
  float side = abs(uv.x - 0.5) * 2;
  float floor_part = smoothstep(0.62 - 0.22 * side * side, 0.98, uv.y);
  float t = time * 0.05;
  float one = cloud(float3(p * float2(6.5, 9.0) + float2(t, t * 3), t * 3.0), 5);
  float two = cloud(float3(p * float2(5.6, 8.0) + float2(7.7 - t, t * 3.4), t * 2.6 + 30), 5);
  float2 born = float2(smoothstep(0.50, 0.74, one), smoothstep(0.54, 0.76, two)) * floor_part * float2(1.05, 0.95);
  // High smoke thins out sooner.
  here *= exp(-passed * lerp(0.15, 0.24, smoothstep(0.5, 1.0, uv.y)));
  here += born * passed * (1 - saturate(here * 0.55));
  return float4(here, 0, 0);
}

float embers(float2 pixel, float amount) {
  float sum = 0, unit = size.y / 1080;
  int layers = detail > 1.5 ? 3 : 1;
  for (int i = 0; i < layers; i++) {
    float cell = (190 + 70 * i) * unit;
    float2 p = pixel / cell;
    p.y += time * (0.075 + 0.028 * i);
    p.x += sin(time * 0.11 + i * 2.1) * 0.22 + i * 0.37;
    float2 id = floor(p);
    float2 a = hash2(id + i * 57), b = hash2(id + 31.7 + i * 91);
    if (a.x > 0.42 * amount)
      continue;
    float phase = b.x * 6.283;
    float2 at = 0.3 + 0.4 * b +
                0.13 * float2(sin(time * (0.35 + a.y * 0.3) + phase), cos(time * (0.27 + b.y * 0.25) + phase));
    float2 away = (frac(p) - at) * cell / unit;
    float grain = lerp(0.8, 1.9, a.y * a.y);
    float r = length(away * float2(1.15, 0.85));
    float life = 0.5 + 0.5 * sin(time * (0.22 + 0.22 * b.y) + phase * 3);
    float spark = 1.4 * smoothstep(grain + 0.9, grain - 0.5, r) + 0.30 * exp(-r * r / (grain * grain * 16));
    sum += spark * life * life * (0.45 + 0.55 * b.x);
  }
  return sum;
}

// Four finer samples for each pixel, then the bite that shrinking takes away.
// A blend of two sizes, the usual way, is soft on anything but 1080p and 4K.
float3 crisp(Texture2D<float4> plate, float2 uv, float level) {
  float3 here = plate.SampleLevel(smooth_clamp, uv, 0).rgb;
  if (level > 0.01) {
    float2 a = float2(0.125, 0.375) / size * max(1, size.x / size.y / (16.0 / 9.0)), b = float2(-a.y, a.x);
    float fine = max(0, level - 1);
    here = (plate.SampleLevel(smooth_clamp, uv + a, fine).rgb + plate.SampleLevel(smooth_clamp, uv - a, fine).rgb +
            plate.SampleLevel(smooth_clamp, uv + b, fine).rgb + plate.SampleLevel(smooth_clamp, uv - b, fine).rgb) / 4;
  }
  float3 around = plate.SampleLevel(smooth_clamp, uv, level + 1).rgb;
  return max(0, here + clamp((here - around) * 0.40, -0.10, 0.10));
}

float3 paint(Texture2D<float4> plate, Texture2D<float4> guide, float4 mood, float2 uv, float2 pixel, float4 s) {
  float2 inside = saturate(uv);
  float outside = saturate(max(abs(uv.x - inside.x), abs(uv.y - inside.y)) * 90);
  float2 full;
  plate.GetDimensions(full.x, full.y);
  // The version of the picture closest to the size of the screen, so that it
  // neither shimmers nor blurs.
  float sharp = max(0, log2(full.x / min(size.x, size.y * 16 / 9)));
  float wide = log2(full.x / 2560);
  float3 still = crisp(plate, inside, sharp);
  // Wider or taller screens carry on with the edge of the picture, out of focus.
  still = lerp(still, plate.SampleLevel(smooth_clamp, inside, 6 + wide).rgb * 0.6, outside);
  if (detail < 0.5)
    return still;

  float4 marks = guide.SampleLevel(smooth_clamp, inside, 0);
  float3 m = marks.rgb;
  m = lerp(m, float3(0.5 * inside.y, 0, 0), outside);
  // Smoke painted into the picture drifts along with the air. Two copies take
  // turns, so neither is ever seen jumping back. The guide's alpha is zero on
  // everything else, which therefore never moves.
  float loose = smoothstep(0.30, 0.90, marks.a) * (1 - outside) * shown;
  if (loose > 0.01) {
    float2 speed = (old_air(pixel / size * float2(1, SEEN)).xy + float2(0, -0.010)) / aspect();
    float3 moved = 0;
    for (int i = 0; i < 2; i++) {
      float turn = frac(time / 11 + i * 0.5);
      float2 there = inside - speed * (turn - 0.5) * 11 * 0.42;
      float free = smoothstep(0.30, 0.90, guide.SampleLevel(smooth_clamp, there, 0).a);
      moved += lerp(still, plate.SampleLevel(smooth_clamp, there, sharp).rgb, free) * (1 - abs(2 * turn - 1));
    }
    still = lerp(still, moved, loose);
  }
  // The light around each spot, which is what makes smoke belong there.
  float3 light = plate.SampleLevel(smooth_clamp, inside, 5.5 + wide).rgb * 0.65 +
                 plate.SampleLevel(smooth_clamp, inside, 7.5 + wide).rgb * 0.55;
  float level = dot(light, float3(0.35, 0.45, 0.2));
  float dark_part = 1 - smoothstep(0.10, 0.55, max(still.r, max(still.g, still.b)));

  float veil = saturate(m.r * mood.x);
  float low = smoothstep(0.35, 1.0, inside.y);
  // Smoke already in the picture thickens and thins instead of standing still.
  float3 color = still * (1 + (s.x - 0.4) * 0.45 * m.r * (0.35 + 0.65 * dark_part));

  // Far haze, then the smoke on the floor in front of it, each hiding a little
  // of what is behind and taking on the light around it.
  // Charcoal and deep red stay two smokes that roll through each other.
  float tint = saturate(s.y * 1.15 * mood.y + saturate((light.r - max(light.g, light.b)) * 3.0) * 0.45);
  float3 shade = lerp(float3(0.085, 0.080, 0.086), float3(0.200, 0.010, 0.018), tint);
  float3 bright = lerp(float3(0.36, 0.34, 0.35), float3(0.60, 0.030, 0.045), tint);
  float strength = 1.0 + 1.6 * saturate(level * 2.2);
  color = lerp(color, color * 0.35 + shade * strength, s.x * veil * 0.85);
  color += bright * strength * s.z * veil * 0.58;

  // Light breathes over many seconds, never in step.
  float breath = noise(float3(time * 0.33, 3.1, 0)) - 0.5;
  float flutter = noise(float3(time * 0.8, 9.4, 0)) - 0.5;
  color += color * m.g * breath * 0.42 * mood.w;
  color += color * m.b * (flutter * 0.38 + 0.05) * mood.w;
  float halo = guide.SampleLevel(smooth_clamp, inside, 4).g;
  color += float3(0.30, 0.014, 0.022) * halo * (0.30 + breath * 0.55) * (0.5 + 0.8 * s.w) * mood.w;

  float spark = embers(pixel, mood.z) * saturate(0.25 + m.r * 1.6) * saturate(0.25 + 1.1 * inside.y);
  color += spark * float3(1.0, 0.13, 0.07);
  return color;
}

// What the picture needs to know about the smoke at one spot.
float4 look(float2 uv) {
  uv.y *= SEEN;
  float2 here = keen(smoke_map, uv).rg;
  float total = here.x + here.y;
  // How much smoke the light from above has to pass on its way down.
  float over = 0;
  for (int i = 1; i <= 6; i++)
    over += dot(smoke_map.SampleLevel(smooth_clamp, uv - float2(0.0016, 0.0062) * i, 0).rg, 1) / 6;
  float lit = 0.85 * (1 - exp(-total * 1.15)) * clamp(1 + (total - over) * 1.8, 0.45, 1.9);
  return float4(1 - exp(-total * 0.75), here.y / max(total, 1e-3), lit, saturate(total * 0.5)) *
         float4(shown, 1, shown, shown);
}

float4 compose(float4 position : SV_Position) : SV_Target {
  float2 uv = position.xy / size;
  float4 s = detail < 0.5 ? 0 : look(uv);
  // The whole picture always fits, whatever the shape of the screen.
  float shape = size.x / size.y / (16.0 / 9.0);
  uv = (uv - 0.5) * float2(max(shape, 1), max(1 / shape, 1)) + 0.5;
  float3 color = paint(plate_new, mask_new, mood_new, uv, position.xy, s);
  if (fade < 1)
    color = lerp(paint(plate_old, mask_old, mood_old, uv, position.xy, s), color, fade);
  // Breaks up steps between nearly black tones.
  color += (hash(float3(position.xy, frac(time) * 61)) - 0.5) / 255;
  return float4(color, 1);
}
)";
} // namespace menu_scene
