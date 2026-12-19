// Vision OS KWin effect — dual-Kawase upsample pass. Original code.
// Recombines a downsampled level back up. 8-tap tent weighting; written
// from scratch from the generic dual-Kawase algorithm description.
#version 140

uniform sampler2D sourceTexture;
uniform vec2 texelSize;   // 1.0 / textureSize(sourceTexture)
uniform float kawaseOffset;     // tap distance in texels for this level

in vec2 texcoord0;
out vec4 fragColor;

void main()
{
    // Finite guards: a NaN offset/texel would smear NaN over
    // the whole backdrop texture and every surface sampling it.
    vec2 ts = mix(texelSize, vec2(0.0),
                  vec2(isnan(texelSize.x), isnan(texelSize.y)));
    float off = isnan(kawaseOffset) ? 0.0
                : clamp(kawaseOffset, 0.0, 8.0);
    vec2 d = ts * off;
    vec4 sum = vec4(0.0);
    sum += texture(sourceTexture, texcoord0 + vec2(-2.0 * d.x, 0.0));
    sum += texture(sourceTexture, texcoord0 + vec2(-d.x,  d.y)) * 2.0;
    sum += texture(sourceTexture, texcoord0 + vec2(0.0,  2.0 * d.y));
    sum += texture(sourceTexture, texcoord0 + vec2( d.x,  d.y)) * 2.0;
    sum += texture(sourceTexture, texcoord0 + vec2( 2.0 * d.x, 0.0));
    sum += texture(sourceTexture, texcoord0 + vec2( d.x, -d.y)) * 2.0;
    sum += texture(sourceTexture, texcoord0 + vec2(0.0, -2.0 * d.y));
    sum += texture(sourceTexture, texcoord0 + vec2(-d.x, -d.y)) * 2.0;
    fragColor = sum / 12.0;
}
