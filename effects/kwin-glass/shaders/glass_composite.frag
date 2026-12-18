// Vision OS KWin effect — glass composite pass. Original code, GPL-3.0-or-later.
//
// Pipeline position (per GITHUB_LIQUID_GLASS_STUDY.md ISO direction):
//   backdrop capture (expanded margin)
//     -> dual Kawase blur (~3 levels, low radius)
//     -> THIS PASS: SDF bezel displacement -> saturation/adaptive tint
//        -> <=1px dispersion -> Fresnel-style specular + inner shadow
//        -> ~1% dither -> AA SDF mask
//
// Design rules encoded here, from the study:
//  - Displacement lives ONLY in the bezel band; the centre is neutral so
//    text and icons above stay sharp. Strength eases as t^2.2 across the
//    bezel (meniscus), normal from the rounded-rect SDF gradient.
//  - No turbulence (wobble, not lens), no rainbow dispersion (<=1px, rim
//    only), no glass-on-glass: one surface, one pass.
//  - One specular silhouette from a global light direction; a faint
//    counter-arc at 35%. No perpetual shimmer — the host moves lightAngle
//    with pointer/velocity and springs it home; this shader is stateless.
//  - Dither kills banding in the tint gradient at ~1/255 amplitude.
//
// STATUS: GLSL-validated with glslangValidator (Arch chroot, Dec 17 2026)
// and written in KWin shader conventions (position/texcoord attributes,
// texcoord0 varying, modelViewProjectionMatrix). The #version line is for
// glslang; the effect strips it at load because KWin's GLShader
// preprocessor prepends its own (#version 140 or 300 es + precision).
// Not yet run in a live KWin session.
#version 140

uniform sampler2D backdropTexture; // Kawase output, expanded-margin capture
uniform vec2 textureSizePx;        // backdropTexture size in pixels
uniform vec4 surfaceRectPx;        // xy = top-left, zw = size, in capture px
uniform float cornerRadiusPx;
uniform float bezelPx;             // displacement band width (10-18)
uniform float rimShiftPx;          // max rim displacement (6-14)
uniform float glassSaturation;          // 1.50-1.75
uniform vec4 tintColor;            // rgb tint, a = tint strength 0..1
uniform float lightAngleRad;       // global specular light direction
uniform float specularStrength;    // 0..1, host scales (unfocused x0.45)
uniform float dispersionPx;        // 0..1, rim only
uniform float ditherAmount;        // ~1.0 = 1/255 amplitude
uniform float opacity;             // materialize/fade, host-driven
uniform float flipBackdropY;
uniform float debugSolid; // 1 = magenta (VM diag, config-gated)       // 1 = backdrop texture stored GL-upright

in vec2 texcoord0;
out vec4 fragColor;

// Signed distance to a rounded rect centred at origin, half-size b,
// corner radius r. Negative inside.
float sdRoundRect(vec2 p, vec2 b, float r)
{
    vec2 q = abs(p) - b + r;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

vec2 sdGradient(vec2 p, vec2 b, float r)
{
    const float e = 0.75; // px; SDF is smooth, small epsilon is stable
    float dx = sdRoundRect(p + vec2(e, 0.0), b, r)
             - sdRoundRect(p - vec2(e, 0.0), b, r);
    float dy = sdRoundRect(p + vec2(0.0, e), b, r)
             - sdRoundRect(p - vec2(0.0, e), b, r);
    vec2 g = vec2(dx, dy);
    float len = length(g);
    return len > 1e-5 ? g / len : vec2(0.0, -1.0);
}

// Interleaved gradient noise — cheap, stable dither source.
float ign(vec2 px)
{
    return fract(52.9829189 * fract(dot(px, vec2(0.06711056, 0.00583715))));
}

void main()
{
    vec2 px = texcoord0 * textureSizePx;
    vec2 centre = surfaceRectPx.xy + surfaceRectPx.zw * 0.5;
    vec2 halfSize = surfaceRectPx.zw * 0.5;
    vec2 p = px - centre;
    float radius = min(cornerRadiusPx, min(halfSize.x, halfSize.y));

    float d = sdRoundRect(p, halfSize, radius);
    // AA mask from the SDF itself: 1px feather, no hard clip edge.
    float mask = smoothstep(0.5, -0.5, d);
    if (debugSolid > 0.5) { fragColor = vec4(1.0, 0.0, 1.0, mask); return; }
    if (mask <= 0.0) {
        fragColor = vec4(0.0);
        return;
    }

    vec2 normal = sdGradient(p, halfSize, radius); // points outward
    float inset = -d;                              // px inside the edge
    float t = clamp(1.0 - inset / max(bezelPx, 1.0), 0.0, 1.0);
    float strength = pow(t, 2.2);                  // meniscus easing

    // Sample toward the centre through the bezel: wallpaper lines bend at
    // the rim, centre (t=0) is untouched. Sign is an A/B visual choice
    // (concave slab vs convex dome) — flip here if Pratik's eye says so.
    vec2 displacedPx = px - normal * (strength * rimShiftPx);
    vec2 uv = displacedPx / textureSizePx;
    // Capture-space px above are y-down (KWin Rect convention). If the
    // blit stored the backdrop GL-upright (row 0 = capture bottom), flip
    // v for sampling only; SDF math stays in y-down space. Host sets
    // this from config until verified on a live KWin session.
    if (flipBackdropY > 0.5)
        uv.y = 1.0 - uv.y;

    // Dispersion: <=1px, scaled by bezel strength, along the normal.
    vec2 dispUv = normal * (dispersionPx * strength) / textureSizePx;
    if (flipBackdropY > 0.5)
        dispUv.y = -dispUv.y;
    vec3 col;
    col.r = texture(backdropTexture, uv + dispUv).r;
    col.g = texture(backdropTexture, uv).g;
    col.b = texture(backdropTexture, uv - dispUv).b;

    // Saturation before tint: glass enriches what is behind it.
    float luma = dot(col, vec3(0.2126, 0.7152, 0.0722));
    col = mix(vec3(luma), col, glassSaturation);

    // Adaptive tint (host picks light/dark + Clear/Tinted strength).
    col = mix(col, tintColor.rgb, tintColor.a);

    // Inner shadow: soft darkening just inside the rim sells thickness.
    float innerShadow = smoothstep(6.0, 0.0, inset) * 0.10;
    col *= 1.0 - innerShadow;

    // Specular: one arc where the rim normal faces the light, plus a
    // 35% counter-arc opposite. Band sits on the rim (inset ~1.5px).
    vec2 lightDir = vec2(cos(lightAngleRad), sin(lightAngleRad));
    float rimBand = smoothstep(3.5, 1.5, inset) * smoothstep(0.0, 1.0, inset);
    float facing = pow(max(dot(normal, lightDir), 0.0), 3.0);
    float counter = pow(max(dot(normal, -lightDir), 0.0), 3.0) * 0.35;
    // Fresnel-ish boost at the very edge of the bezel.
    float fresnel = pow(t, 3.0) * 0.25;
    col += vec3(1.0) * rimBand * (facing + counter + fresnel)
         * specularStrength;

    // Dither last, ~1/255, before masking.
    col += (ign(px) - 0.5) * (ditherAmount / 255.0);

    fragColor = vec4(col, mask * opacity);
}
