// shaders/grid.vert
#version 440

layout(location = 0) in vec4 qt_Vertex;
layout(location = 1) in vec2 qt_MultiTexCoord0;

layout(location = 0) out vec2 coord;

layout(std140, binding = 0) uniform buf {
    mat4  qt_Matrix;
    float qt_Opacity;

    float u_zoom;
    float u_offsetX;
    float u_offsetY;
    float u_gridSize;
    float u_dpr;
    vec2  u_viewSize;

    // NEW (kept in block for std140 layout matching; not used in vertex)
    vec4  u_bgColor;
    vec4  u_minorColor;
    vec4  u_majorColor;
    vec4  u_dragRect;
    vec4  u_dragLight;
    float u_dragRadius;
    vec4 u_menuRect;
    vec4 u_menuLight;
    float u_menuRadius;
    vec4 u_panelRect;
    vec4 u_panelLight;
    float u_panelRadius;
    vec4 u_windowRect;
    vec4 u_windowLight;
    vec4 u_promptRect;
    vec4 u_dropdownRect;
    vec2 u_promptGlow;
    vec2 u_dropdownGlow;
    float u_screenGlowRadius;
    float u_edit;
} ubuf;

void main()
{
    coord = qt_MultiTexCoord0;
    gl_Position = ubuf.qt_Matrix * qt_Vertex;
}
