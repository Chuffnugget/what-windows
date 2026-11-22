// shaders/grid.frag
#version 440

layout(location = 0) in vec2 coord;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4  qt_Matrix;
    float qt_Opacity;

    float u_zoom;
    float u_offsetX;
    float u_offsetY;
    float u_gridSize;
    float u_dpr;
    vec2  u_viewSize;

    // NEW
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

float lineMask(float distPx)
{
    float aa = max(0.75, fwidth(distPx));
    return 1.0 - smoothstep(0.0, aa, distPx);
}

vec4 over(vec4 base, vec3 color, float alpha)
{
    return vec4(color * alpha + base.rgb * (1.0 - alpha), alpha + base.a * (1.0 - alpha));
}

vec4 illuminate(vec4 base, vec2 point, vec4 rect, vec4 light, float radius, float lines)
{
    if (light.a <= 0.001)
        return base;
    vec2 halfSize = rect.zw * 0.5;
    vec2 outside = max(abs(point - rect.xy - halfSize) - halfSize, vec2(0.0));
    float strength = (1.0 - smoothstep(0.0, max(radius, 0.001), length(outside))) * light.a;
    return over(base, light.rgb, strength * (0.04 + 0.66 * lines));
}

void main()
{
    vec2 fragPx = coord * ubuf.u_viewSize;
    vec2 p      = fragPx * ubuf.u_dpr;
    vec2 off    = vec2(ubuf.u_offsetX, ubuf.u_offsetY) * ubuf.u_dpr;

    float minorStep = max(4.0, ubuf.u_gridSize * ubuf.u_zoom * ubuf.u_dpr);
    float majorStep = minorStep * 5.0;

    float showMinor    = step(6.0, minorStep);
    float minorOpacity = clamp((minorStep - 6.0) / 10.0, 0.0, 1.0) * showMinor;

    float showMajor    = step(6.0, majorStep);
    float majorOpacity = clamp((majorStep - 6.0) / 14.0, 0.0, 1.0) * showMajor;

    float mx = mod(off.x, minorStep);
    float my = mod(off.y, minorStep);

    float gx = mod(p.x + mx, minorStep);
    float gy = mod(p.y + my, minorStep);

    float dx = min(gx, minorStep - gx);
    float dy = min(gy, minorStep - gy);

    float minorLine = max(lineMask(dx), lineMask(dy));

    float Mx = mod(off.x, majorStep);
    float My = mod(off.y, majorStep);

    float Gx = mod(p.x + Mx, majorStep);
    float Gy = mod(p.y + My, majorStep);

    float Dx = min(Gx, majorStep - Gx);
    float Dy = min(Gy, majorStep - Gy);

    float majorLine = max(lineMask(Dx), lineMask(Dy));

    // NEW: colours come from QML (RGBA, non-premultiplied)
    vec4 bg    = ubuf.u_bgColor;
    vec4 minor = ubuf.u_minorColor;
    vec4 major = ubuf.u_majorColor;

    vec4 col = vec4(bg.rgb * bg.a, bg.a);
    col = over(col, minor.rgb, minorOpacity * minorLine * minor.a);
    col = over(col, major.rgb, majorOpacity * majorLine * major.a);

    // A soft light around the moving card, evaluated in board units.
    // It shares the grid pass and is covered naturally by the widget layer.
    float litLines = max(minorOpacity * minorLine, majorOpacity * majorLine);
    if (ubuf.u_dragLight.a > 0.001) {
        vec2 world = (fragPx + vec2(ubuf.u_offsetX, ubuf.u_offsetY)) / max(ubuf.u_zoom, 0.0001);
        col = illuminate(col, world, ubuf.u_dragRect, ubuf.u_dragLight, ubuf.u_dragRadius, litLines);
    }

    col = illuminate(col, fragPx, ubuf.u_menuRect, ubuf.u_menuLight, ubuf.u_menuRadius, litLines);
    col = illuminate(col, fragPx, ubuf.u_panelRect, ubuf.u_panelLight, ubuf.u_panelRadius, litLines);
    col = illuminate(col, fragPx, ubuf.u_promptRect, vec4(ubuf.u_windowLight.rgb, ubuf.u_promptGlow.x), ubuf.u_promptGlow.y, litLines);
    col = illuminate(col, fragPx, ubuf.u_dropdownRect, vec4(ubuf.u_windowLight.rgb, ubuf.u_dropdownGlow.x), ubuf.u_dropdownGlow.y, litLines);
    col = illuminate(col, fragPx, ubuf.u_windowRect, ubuf.u_windowLight, ubuf.u_screenGlowRadius, litLines);
    col = over(col, ubuf.u_windowLight.rgb, ubuf.u_edit * 0.22 * litLines);
    fragColor = col * ubuf.qt_Opacity;
}
