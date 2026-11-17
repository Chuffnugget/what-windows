#version 440
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float reveal;
    vec2 contentSize;
    float intensity;
    float phasePower;
};
layout(binding = 1) uniform sampler2D source;

void main()
{
    vec2 uv = qt_TexCoord0;
    float phase = clamp(reveal, 0.0, 1.0);
    float strength = sin(pow(phase, phasePower) * 3.14159265) * intensity;
    vec2 envelope = min(vec2(1.0), min(uv, 1.0 - uv) * 18.0);
    uv.x += sin(uv.y * 15.0 - phase * 5.0) * envelope.x * strength * 10.0 / max(contentSize.x, 1.0);
    uv.y += sin(uv.x * 10.0 + phase * 4.0) * envelope.y * strength * 3.0 / max(contentSize.y, 1.0);
    fragColor = texture(source, clamp(uv, vec2(0.0), vec2(1.0))) * qt_Opacity;
}
