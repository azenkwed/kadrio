#version 440
// Rebuild with Qt 6.8 qsb --qt6 -o sharpen.frag.qsb sharpen.frag
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(binding = 1) uniform sampler2D source;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 stepSize;
};

void main()
{
    vec2 uv = qt_TexCoord0;
    vec2 dx = vec2(stepSize.x, 0.0);
    vec2 dy = vec2(0.0, stepSize.y);
    vec4 center = texture(source, uv);
    vec3 mean = 0.25 * (texture(source, uv - dx).rgb + texture(source, uv + dx).rgb
                      + texture(source, uv - dy).rgb + texture(source, uv + dy).rgb);
    // Limit overshoot and sharpen luminance without boosting chroma noise.
    float detail = dot(center.rgb - mean, vec3(0.2126, 0.7152, 0.0722));
    float boost = clamp(0.45 * detail, -0.035, 0.035);
    fragColor = qt_Opacity * vec4(clamp(center.rgb + boost, vec3(0.0), vec3(center.a)), center.a);
}
