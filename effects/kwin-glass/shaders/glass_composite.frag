// Vision OS KWin effect — glass composite pass. GPL-3.0-or-later.
// Exponential magnification profile + angular glow adapted from
// OverShifted/LiquidGlass (MIT, (c) Sepehr Kalanaki) — see
// docs/LIQUID_GLASS_SOURCES.md for attribution. Ingredient checklist
// cross-checked against ybouane/liquidglass (attribution kept).
//
// Pipeline position (per GITHUB_LIQUID_GLASS_STUDY.md ISO direction):
//   backdrop capture (expanded margin)
//     -> dual Kawase blur (light interior frost, 5-13px class)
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
//  - Specular is a TOP arc wrapping into the corners and fading
//    down the sides (video rim), tinted by the local backdrop
//    colour the side rims catch; counter-arc only 12% so the
//    bottom never closes into a chalk ring. No shimmer — light fixed
//    (config LightAngleDeg, top-left by default); this shader is
//    stateless and the arc never moves under the pointer.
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
uniform float bezelPx;             // displacement band width (<=24, Dock 22)
uniform float rimShiftPx;          // max rim displacement (<=24, Dock 20)
uniform float rimCurve;            // OverShifted exponent (1.6 plates, 1.4 Dock/CC)
uniform float glassSaturation;     // 1.0-1.40, hue-safe rescale below
uniform vec4 tintColor;            // rgb tint, a = tint strength 0..1
uniform vec2 lightDir;             // global specular light direction (host: cos/sin once, not per pixel)
uniform float specularStrength;    // 0..1, host scales per kind/appearance
uniform float innerShadowStrength; // host: appearance-scaled, 0 = Tier A/solid
uniform float dispersionPx;        // <=1 logical px, rim only (host scales)
uniform float ditherAmount;        // ~1.0 = 1/255 amplitude
uniform float opacity;             // materialize/fade, host-driven
uniform float deviceScale;         // logical->device px (band widths)
uniform float flipBackdropY;
uniform float debugSolid;
uniform vec4 pillRects[24];  // xy=top-left zw=size, capture px
uniform vec4 pillBoundsPx;   // union of pill rects, capture px (host)
uniform float pillRadii[24];
uniform int pillCount;        // 0 = whole-surface SDF // 1 = magenta (VM diag, config-gated)       // 1 = backdrop texture stored GL-upright

in vec2 texcoord0;
out vec4 fragColor;

// Signed distance to a rounded rect centred at origin, half-size b,
// corner radius r. Negative inside.
float sdRoundRect(vec2 p, vec2 b, float r)
{
    vec2 q = abs(p) - b + r;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

vec2 sdGradient(vec2 p, vec2 b, float r, float e)
{
    // e in device px (host scale applied): SDF is smooth, small
    // epsilon is stable at any scale.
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
    // Safety caps in-shader (defence in depth: host presets are
    // not trusted blindly). Small capsules keep a neutral centre:
    // bezel/rim can never exceed the smaller half-dimension.
    // A NaN surface/texture rect poisons centre, SDF and mask
    // together (max(NaN, 1) is undefined, comparisons all
    // false): bail to transparent instead of an unmasked or
    // blanked surface. Host geometry is finite; last line.
    if (any(isnan(textureSizePx)) || any(isnan(surfaceRectPx))) {
        fragColor = vec4(0.0);
        return;
    }
    vec2 texSize = max(textureSizePx, vec2(1.0));
    vec2 surfSize = max(surfaceRectPx.zw, vec2(1.0));
    vec2 px = texcoord0 * texSize;
    vec2 centre = surfaceRectPx.xy + surfSize * 0.5;
    vec2 halfSize = surfSize * 0.5;
    vec2 p = px - centre;
    float minHalf = min(halfSize.x, halfSize.y);
    // isnan guards before every clamp: clamp(NaN, lo, hi) is
    // undefined in GLSL and in practice propagates, so one
    // non-finite uniform (host bug, config typo) could blank
    // or un-mask the whole surface instead of degrading to
    // neutral glass. Host sanitises too (glassparams); this
    // is the last line, per uniform, to its neutral value.
    float radius = clamp(isnan(cornerRadiusPx) ? 0.0 : cornerRadiusPx,
                         0.0, minHalf);
    float bezel = clamp(isnan(bezelPx) ? 1.0 : bezelPx,
                        1.0, max(minHalf, 1.0));
    float rimShift = clamp(isnan(rimShiftPx) ? 0.0 : rimShiftPx,
                           0.0, bezel);
    float saturation = clamp(isnan(glassSaturation) ? 1.0
                                                     : glassSaturation,
                             1.0, 1.40); // study cap; never desaturate
    float tintA = clamp(isnan(tintColor.a) ? 0.0 : tintColor.a,
                        0.0, 1.0);
    float specStrength = clamp(isnan(specularStrength) ? 0.0
                                                       : specularStrength,
                               0.0, 1.0);
    float innerShadowAmp = clamp(isnan(innerShadowStrength)
                                     ? 0.0 : innerShadowStrength,
                                 0.0, 0.15);
    float dither = clamp(isnan(ditherAmount) ? 0.0 : ditherAmount,
                         0.0, 4.0);
    float alpha = clamp(isnan(opacity) ? 0.0 : opacity, 0.0, 1.0);
    // Fully faded: host bails before capture, but a stale uniform
    // must never composite a ghost over the wallpaper.
    if (alpha <= 0.0) {
        fragColor = vec4(0.0);
        return;
    }
    // Fixed band widths below are logical px; the surface rect /
    // pill rects arrive in device px, so scale the bands or a 2x
    // display gets half-width specular/inner-shadow/mask feather.
    // Floor matches the host's downscale truth: an over-cap
    // capture at geoScale ~0.4 clamped to 0.5 here widened the
    // mask feather / rim bands past their logical width.
    float dscale = clamp(isnan(deviceScale) ? 1.0 : deviceScale,
                         0.1, 4.0);
    // Dispersion arrives host-scaled to device px (<=1 logical);
    // clamping to a flat 1.0 here halved the fringe on 2x displays
    // -- the one band the scale-true pass missed.
    float dispersion = clamp(isnan(dispersionPx) ? 0.0 : dispersionPx,
                             0.0, dscale);

    // Host sends cos/sin (unit), but a zero/NaN direction would
    // kill the arc and shade-side together; fall back to the
    // shipped top-left light instead of a flat rim.
    vec2 light = lightDir;
    float lightLen = length(light);
    light = (lightLen > 1e-4 && !isnan(lightLen))
        ? light / lightLen : normalize(vec2(-0.7071, -0.7071));

    float d = sdRoundRect(p, halfSize, radius);
    // Per-pill refraction: nearest pill SDF wins, so displacement,
    // specular and mask bend at each pill edge (panel-less CC),
    // not the overlay window edge. Gradient follows the winner.
    vec2 gradP = p; vec2 gradHalf = halfSize; float gradR = radius;
    if (pillCount > 0) {
        // Panel-less overlays are mostly transparent area between
        // pills: outside the union bounds (+ AA feather) the mask
        // is 0, so exit before the 24-pill SDF loop instead of
        // paying it for every transparent pixel of a 392px-wide
        // Notification Centre surface.
        vec2 bMin = pillBoundsPx.xy - dscale;
        vec2 bMax = pillBoundsPx.xy + pillBoundsPx.zw + dscale;
        // NaN bounds make every comparison false and the exit
        // silently never fires (correct but slow); say so
        // explicitly rather than relying on that.
        if (!any(isnan(pillBoundsPx))
            && (any(lessThan(px, bMin))
                || any(greaterThan(px, bMax)))) {
            fragColor = vec4(0.0);
            return;
        }
        // Rects NEST (Search/Launcher plate + capsule inside it,
        // dropdown + submenu): the owner is the pill whose EDGE
        // is nearest -- among pills containing the pixel the
        // largest SDF, outside all of them the smallest. Taking
        // the smallest SDF (deepest) let the plate win everywhere
        // inside the capsule, so the capsule rim got no bend /
        // specular / inner shadow at all. Mirror of the pure
        // glassparams pillWinnerIndex, logic-tested there.
        float dIn = -1e6;  // best (largest) containing SDF
        float dOut = 1e6;  // best (smallest) outside SDF
        vec2 inP = p; vec2 inHalf = halfSize; float inR = radius;
        vec2 outP = p; vec2 outHalf = halfSize; float outR = radius;
        int pills = clamp(pillCount, 0, 24);
        for (int i = 0; i < 24; ++i) {
            if (i >= pills) break;
            // NaN/degenerate rect: max(NaN, 1) is undefined and
            // a NaN SDF silently never wins -- skip explicitly
            // so one bad slot cannot poison the winner search.
            if (any(isnan(pillRects[i]))
                || any(lessThanEqual(pillRects[i].zw, vec2(0.0))))
                continue;
            vec2 hs = max(pillRects[i].zw * 0.5, vec2(1.0));
            vec2 pp = px - (pillRects[i].xy + hs);
            // Bbox lower bound: dd >= lower always. A pill with
            // lower >= 0 cannot contain the pixel, and if lower
            // also cannot beat the current outside winner its
            // SDF decides nothing -- skip it. (The old skip,
            // lower >= d, assumed smallest-SDF-wins and would
            // skip the nested capsule whose edge is nearer.)
            vec2 boxD = abs(pp) - hs;
            float lower = length(max(boxD, vec2(0.0)))
                        + min(max(boxD.x, boxD.y), 0.0);
            if (lower >= 0.0 && lower >= dOut) continue;
            float rr = clamp(isnan(pillRadii[i]) ? 0.0
                                                  : pillRadii[i],
                             0.0, min(hs.x, hs.y));
            float dd = sdRoundRect(pp, hs, rr);
            if (dd < 0.0) {
                if (dd > dIn) {
                    dIn = dd; inP = pp; inHalf = hs; inR = rr;
                }
            } else if (dd < dOut) {
                dOut = dd; outP = pp; outHalf = hs; outR = rr;
            }
            // No deep-inside early break any more: deep inside
            // the plate can still be at the capsule's edge, and
            // only the remaining pills can say so.
        }
        if (dIn > -1e5) {
            d = dIn; gradP = inP; gradHalf = inHalf; gradR = inR;
        } else {
            d = dOut; gradP = outP; gradHalf = outHalf; gradR = outR;
        }
    }
    // AA mask from the SDF itself: 1px feather, no hard clip edge.
    float mask = 1.0 - smoothstep(-0.5 * dscale, 0.5 * dscale, d);
    if (debugSolid > 0.5) { fragColor = vec4(1.0, 0.0, 1.0, mask); return; }
    if (mask <= 0.0) {
        fragColor = vec4(0.0);
        return;
    }

    float inset = -d;                              // px inside the edge
    // Bezel clamps to the WINNING pill, not the surface: a small
    // pill (banner card, search capsule) under a 12px bezel never
    // reached a neutral centre, so its whole face displaced.
    // Floored at 1: inset/bezelEff below must never divide by a
    // zero bezel (GenericWindow preset bezel is 0; the clamp at
    // the top already floors it, this keeps the invariant local).
    float bezelEff = max(min(bezel,
                             max(min(gradHalf.x, gradHalf.y) * 0.75, 1.0)),
                         1.0);
    // Rim travel clamps to the EFFECTIVE bezel too: it was clamped
    // only to the preset bezel, so a 16px-tall pill (bezelEff 6)
    // displaced 8px -- past its own centre, sampling the far side
    // of the pill and inverting the bend at the middle.
    rimShift = min(rimShift, bezelEff);
    float t = clamp(1.0 - inset / bezelEff, 0.0, 1.0);
    // OverShifted exponential magnification profile (MIT, adapted):
    // sharper bend at the rim, smoother neutral centre than t^2.2,
    // closer to macOS Liquid Glass edge lensing. t=1 at edge, 0 centre.
    float curveK = clamp(isnan(rimCurve) ? 1.6 : rimCurve, 0.5, 4.0);
    float curveE = exp(-curveK);
    float strength = (exp(-curveK * (1.0 - t)) - curveE) / (1.0 - curveE);
    // The SDF gradient (4 extra SDF evals) is only read by the
    // bezel displacement and the rim arc/shade bands. Deep in the
    // neutral centre -- most pixels of a large plate -- none of
    // them apply, so skip it there.
    // (arc/shade bands reach 6px, past a tiny pill's bezelEff,
    // so the gate is the wider of the two reaches)
    bool edgeWork = inset < max(bezelEff, 9.0 * dscale)
        && (rimShift > 0.0 || specStrength > 0.0
            || innerShadowAmp > 0.0);
    vec2 normal = edgeWork
        ? sdGradient(gradP, gradHalf, gradR, 0.75 * dscale)
        : vec2(0.0, -1.0);

    // Sample toward the centre through the bezel: wallpaper lines bend at
    // the rim, centre (t=0) is untouched. Sign is an A/B visual choice
    // (concave slab vs convex dome) — flip here if Pratik's eye says so.
    vec2 displacedPx = px - normal * (strength * rimShift);
    // Clamp inside the capture (half-texel inset) so screen-edge
    // surfaces never smear edge pixels through GL_CLAMP_TO_EDGE.
    displacedPx = clamp(displacedPx, vec2(0.5), texSize - 0.5);
    vec2 uv = displacedPx / texSize;
    // Capture-space px above are y-down (KWin Rect convention). If the
    // blit stored the backdrop GL-upright (row 0 = capture bottom), flip
    // v for sampling only; SDF math stays in y-down space. Host sets
    // this from config until verified on a live KWin session.
    if (flipBackdropY > 0.5)
        uv.y = 1.0 - uv.y;

    // Dispersion: <=1px, scaled by bezel strength, along the normal.
    // No displacement (rimShift 0: Tier A / solid) = no fringing.
    vec2 dispUv = normal * (dispersion * strength
                            * step(0.001, rimShift)) / texSize;
    if (flipBackdropY > 0.5)
        dispUv.y = -dispUv.y;
    vec3 col;
    // Dispersion is rim-only: in the neutral centre (strength 0,
    // most pixels) the three channel fetches sample the identical
    // texel. One fetch there, three only where the fringe lives.
    if (dispersion * strength > 0.001 && rimShift > 0.001) {
        col.r = texture(backdropTexture, uv + dispUv).r;
        col.g = texture(backdropTexture, uv).g;
        col.b = texture(backdropTexture, uv - dispUv).b;
    } else {
        col = texture(backdropTexture, uv).rgb;
    }

    // Saturation before tint: glass enriches what is behind it.
    // Hue-safe: a vivid channel near 1.0 (blue art under CC pills)
    // pushed past 1.0 by the 1.38 lift clipped at the final clamp
    // and shifted hue; rescale the lift per pixel so the peak /
    // trough just touches the gamut edge instead of clipping.
    if (saturation > 1.001) {
    float luma = dot(col, vec3(0.2126, 0.7152, 0.0722));
    float peak = max(col.r, max(col.g, col.b));
    float trough = min(col.r, min(col.g, col.b));
    float satEff = saturation;
    if (peak > luma)
        satEff = min(satEff, (1.0 - luma) / max(peak - luma, 1e-4));
    if (trough < luma)
        satEff = min(satEff, luma / max(luma - trough, 1e-4));
    col = mix(vec3(luma), col, max(satEff, 1.0));
    }

    // Adaptive tint (host picks light/dark + Clear/Tinted strength).
    if (tintA > 0.001) {
        vec3 tintRgb = clamp(tintColor.rgb, 0.0, 1.0);
        // clamp() does not rescue NaN channels (see above).
        tintRgb = mix(tintRgb, vec3(1.0),
                      vec3(isnan(tintColor.r), isnan(tintColor.g),
                           isnan(tintColor.b)));
        col = mix(col, tintRgb, tintA);
    }

    // Inner shadow: soft darkening just inside the rim sells
    // thickness, stronger on the side away from the light (the
    // slab's shaded inner wall), faint on the lit side. Amplitude
    // is host-scaled by appearance (glassparams innerShadowFor);
    // Tier A frost / solid surfaces arrive with 0, no dark band.
    // Edge light only where the host asked for it: Tier A frost
    // and solid surfaces arrive with both strengths at 0, and
    // they are the LARGE surfaces (generic windows) -- skipping
    // the arc/shade math there is a coherent uniform branch.
    // Both bands die by 6px inset (inner shadow reach; the
    // specular rim band ends at 4.5px): gate the whole block
    // on inset so centre pixels of large plates skip the
    // pow/dot arc math entirely, not just its result.
    if ((specStrength > 0.0 || innerShadowAmp > 0.0)
        && inset < 9.0 * dscale) {
        float shadeSide = 0.45 + 0.55 * max(dot(normal, -light), 0.0);
        float innerShadow = (1.0 - smoothstep(0.0, 6.0 * dscale, inset))
                            * innerShadowAmp * shadeSide;
        col *= 1.0 - innerShadow;

        // Specular rim WRAP (video 00:49/03:27): bright along
        // the full top edge, wrapping into the corners, fading
        // down the sides; the bottom carries shade, not light.
        // normal.y is -1 at the top, 0 at the sides, +1 at the
        // bottom (y-down capture space), so topWrap is 1 across
        // the top, ~0.6 at the corners, 0 at mid-side. A small
        // directional term keeps the global light readable, and
        // the counter-arc is 12% -- 35% closed the rim into a
        // uniform outline, worst in dark mode (chalk ring).
        // Dec 24: crisper rim (mac top edge is a 1-2px
        // bright line, f-0053/f-0057): inner feather
        // 1.0->0.75px so the arc peaks at the edge.
        float rimBand = (1.0 - smoothstep(1.5 * dscale, 4.5 * dscale, inset))
                      * smoothstep(0.0, 0.75 * dscale, inset);
        float topWrap = pow(clamp(-normal.y, 0.0, 1.0), 1.5);
        float facing = topWrap * 0.85
                     + pow(max(dot(normal, light), 0.0), 3.0) * 0.30;
        float counter = pow(max(dot(normal, -light), 0.0), 3.0) * 0.12;
        // Fresnel-ish boost at the very edge of the bezel.
        float fresnel = pow(t, 3.0) * 0.22; // Dec 24 rim-only lens glint
        // Cap the combined arc so specular can never blow past
        // white before the final clamp.
        // Cap 0.65->0.80 (Dec 24): presets now carry
        // specular 0.65-0.72 for the mac bright top rim;
        // the old cap silently clipped every plate arc
        // back to the faint outline Pratik rejected.
        float specular = min(rimBand * (facing + counter + fresnel)
                             * specStrength, 0.80);
        // Side rims catch the local band colour (yellow-ish
        // left, blue-ish right in the video), the top reads
        // near-white: blend the arc colour toward the saturated
        // local backdrop away from the top, then screen-blend
        // so no channel clips or shifts hue.
        // ybouane checklist (reference only): second fill light from
        // lower-opposite, bevel highlight band just inside the rim,
        // faint caustic brightening opposite the key light, plus
        // OverShifted-style angular glow gated to the bezel band.
        // All kept faint: macOS rim never closes into a chalk ring.
        vec2 fillLight = normalize(vec2(-light.y, -light.x) * 0.6
                                   + vec2(0.0, 0.8));
        float fill = pow(max(dot(normal, fillLight), 0.0), 4.0) * 0.10;
        float bevelBand = smoothstep(2.5 * dscale, 4.5 * dscale, inset)
                        * (1.0 - smoothstep(4.5 * dscale, 8.0 * dscale, inset));
        float bevel = bevelBand * (0.25 + 0.75 * topWrap) * 0.12;
        float caustic = (1.0 - smoothstep(0.0, 9.0 * dscale, inset))
                      * pow(max(dot(normal, -light), 0.0), 2.0) * 0.05;
        float rimAngle = atan(normal.y, normal.x);
        float lightAngle = atan(light.y, light.x);
        float angularGlow = pow(max(sin(rimAngle - lightAngle + 1.5707963), 0.0), 6.0)
                          * strength * 0.08;
        specular = min(specular + rimBand * fill * specStrength
                       + bevel * specStrength + caustic * specStrength
                       + rimBand * angularGlow * specStrength, 0.85);
        vec3 arcColour = mix(vec3(1.0),
                             clamp(col * 1.7, 0.0, 1.0),
                             (1.0 - topWrap) * 0.45);
        col += (arcColour - col) * specular;
    }

    // Dither last, ~1/255, before masking. Host zeroes it for a
    // solid tint (Reduce Transparency must be a clean solid, not
    // a noisy one) and scales it with opacity so a fading
    // surface does not sparkle against the wallpaper.
    // Surface-relative dither coordinates: capture-space px shifts
    // whenever the capture margin changes (Clear<->Tinted drag
    // changes blur, hence margin), and the pattern jumped/sparkled
    // mid-drag. Anchored to the surface it is stable.
    if (dither > 0.001)
        col += (ign(px - surfaceRectPx.xy) - 0.5) * (dither / 255.0);

    fragColor = vec4(clamp(col, 0.0, 1.0), mask * alpha);
}
