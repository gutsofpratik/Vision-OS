#version 440
// Vision OS (original, batch852 F1): window corner clip. The
// GlassWindow content layer is multiplied by an analytic
// rounded-rect alpha (per-corner top/bottom radii) so app
// content -- sidebar glass, scroll content, images, sheets --
// can never paint square into the corner notch over the
// wallpaper (mac grammar: the window corner is a hard clip).
// GlassWindow only enables this layer on a hardware RHI backend;
// under software RHI shaders render nothing (GlassIcon trap,
// Dec 19), so there the layer stays off and chrome paint alone
// defines the corners, exactly as before -- never a blank window.
//
// Build: qsb --qt6 -o cornerclip.frag.qsb cornerclip.frag
// (CMake qt_add_shaders does this; see apps/glass-ui/CMakeLists.txt)

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 itemSize;      // window content size in px
    float topR;         // top corner radius px (0 maximised/fullscreen)
    float bottomR;      // bottom corner radius px (0 fullscreen)
};

layout(binding = 1) uniform sampler2D source;

void main()
{
    vec2 p = qt_TexCoord0 * itemSize;
    vec2 c = itemSize * 0.5;
    vec2 q = p - c;
    float r = q.y < 0.0 ? topR : bottomR;
    vec2 d = abs(q) - c + r;
    float dist = length(max(d, 0.0)) + min(max(d.x, d.y), 0.0) - r;
    // 1px antialiased edge (F2), hard clip beyond it.
    float alpha = 1.0 - smoothstep(-0.5, 0.5, dist);
    fragColor = texture(source, qt_TexCoord0) * alpha * qt_Opacity;
}
