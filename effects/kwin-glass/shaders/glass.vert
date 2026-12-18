// Vision OS KWin effect — vertex stage. Original code, GPL-3.0-or-later.
// KWin shader conventions (verified against KWin 6.8.4 libkwin strings +
// opengl/glvertexbuffer.h VA_Position=0 / VA_TexCoord=1): attributes are
// `position` and `texcoord` (vec4, .st used), varying `texcoord0`, uniform
// `modelViewProjectionMatrix`. ShaderManager binds attribute locations by
// name, so no layout(location=) qualifiers (invalid in GLSL 140 anyway).
// The #version line exists for glslangValidator; the effect strips it at
// load time because KWin's GLShader preprocessor prepends its own version
// header (#version 140 desktop / 300 es + precision on GLES).
#version 140

in vec4 position;
in vec4 texcoord;

uniform mat4 modelViewProjectionMatrix;

out vec2 texcoord0;

void main()
{
    texcoord0 = texcoord.st;
    gl_Position = modelViewProjectionMatrix * position;
}
