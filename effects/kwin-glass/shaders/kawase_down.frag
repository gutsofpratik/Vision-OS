// Vision OS KWin effect — dual-Kawase downsample pass. Original code.
// One step of the blur chain that feeds the glass composite. The composite
// wants LOW blur (1.5-4px equivalent): something sharp must remain for the
// bezel to bend, so the chain is short (~3 levels) and the radius small.
// Technique: classic dual-Kawase (centre-weighted 5-tap) — a published,
// generic algorithm; this implementation is written from scratch.
#version 140

uniform sampler2D sourceTexture;
uniform vec2 texelSize;   // 1.0 / textureSize(sourceTexture)
uniform float kawaseOffset;     // tap distance in texels for this level

in vec2 texcoord0;
out vec4 fragColor;

void main()
{
    vec2 d = texelSize * kawaseOffset;
    vec4 sum = texture(sourceTexture, texcoord0) * 4.0;
    sum += texture(sourceTexture, texcoord0 + vec2(-d.x, -d.y));
    sum += texture(sourceTexture, texcoord0 + vec2( d.x, -d.y));
    sum += texture(sourceTexture, texcoord0 + vec2(-d.x,  d.y));
    sum += texture(sourceTexture, texcoord0 + vec2( d.x,  d.y));
    fragColor = sum / 8.0;
}
