#version 330 core
layout(location = 0) in vec3 a_Position;
layout(location = 1) in float a_Shade;
layout(location = 2) in vec3 i_Origin;
layout(location = 3) in vec3 i_B;
layout(location = 4) in vec3 i_C;
layout(location = 5) in vec3 i_D;
layout(location = 6) in vec4 i_Color;
layout(location = 7) in vec3 i_OccluderMinimum;
layout(location = 8) in vec3 i_OccluderMaximum;
uniform bool u_Box;
uniform vec3 u_Offset;
uniform vec2 u_Projection;
uniform bool u_RevealEnabled;
uniform vec3 u_RevealFocus;
uniform bool u_PointerReveal;
uniform vec3 u_PointerRay;
out vec3 v_Color;
out float v_Emission;
out float v_Fog;
flat out float v_Opacity;

float coverage(vec3 focus, vec3 minimum, vec3 maximum)
{
    // The isometric camera ray runs toward the viewer along (1, 1, 1).
    // Its screen position is constant while its depth becomes nearer.
    vec3 entry = minimum - focus;
    vec3 exit = maximum - focus;
    float first = max(entry.x, max(entry.y, entry.z));
    float last = min(exit.x, min(exit.y, exit.z));
    // Fade just before silhouette contact to avoid popping at the building edge.
    return smoothstep(-10.0, 0.0, last - max(first, 0.0)) * smoothstep(-8.0, 0.0, last);
}

void main()
{
    vec3 local = u_Box ? a_Position * i_B
                       : mix(mix(vec3(0.0), i_B, a_Position.x), mix(i_D, i_C, a_Position.x), a_Position.y);
    vec3 p = i_Origin + local + u_Offset;
    gl_Position = vec4((p.x - p.y) * u_Projection.x, -(0.5 * (p.x + p.y) - p.z) * u_Projection.y,
                       -(p.x + p.y + p.z) * 0.00005, 1.0);
    v_Color = i_Color.rgb * a_Shade;
    v_Emission = i_Color.a;
    // Coordinates already include the camera-relative batch/instance offset.
    v_Fog = smoothstep(650.0, 2100.0, length(p.xy));
    v_Opacity = 1.0;
    if (u_PointerReveal && all(greaterThan(i_OccluderMaximum, i_OccluderMinimum)))
    {
        float covered = coverage(u_PointerRay, i_OccluderMinimum + u_Offset, i_OccluderMaximum + u_Offset);
        v_Opacity = mix(1.0, 0.22, covered);
    }
    if (u_RevealEnabled && all(greaterThan(i_OccluderMaximum, i_OccluderMinimum)))
    {
        vec3 minimum = i_OccluderMinimum + u_Offset;
        vec3 maximum = i_OccluderMaximum + u_Offset;
        vec2 focusScreen = vec2(u_RevealFocus.x - u_RevealFocus.y,
                                0.5 * (u_RevealFocus.x + u_RevealFocus.y) - u_RevealFocus.z);
        vec2 screenMinimum = vec2(minimum.x - maximum.y, 0.5 * (minimum.x + minimum.y) - maximum.z);
        vec2 screenMaximum = vec2(maximum.x - minimum.y, 0.5 * (maximum.x + maximum.y) - minimum.z);
        // Reject distant building silhouettes before the detailed body-ray checks.
        if (all(greaterThanEqual(focusScreen, screenMinimum - vec2(32.0, 24.0))) &&
            all(lessThanEqual(focusScreen, screenMaximum + vec2(32.0, 64.0))))
        {
            float covered = coverage(u_RevealFocus + vec3(0.0, 0.0, 6.0), minimum, maximum);
            covered = max(covered, coverage(u_RevealFocus + vec3(0.0, 0.0, 18.0), minimum, maximum));
            covered = max(covered, coverage(u_RevealFocus + vec3(0.0, 0.0, 32.0), minimum, maximum));
            covered = max(covered, coverage(u_RevealFocus + vec3(-6.0, 6.0, 18.0), minimum, maximum));
            covered = max(covered, coverage(u_RevealFocus + vec3(6.0, -6.0, 18.0), minimum, maximum));
            v_Opacity = min(v_Opacity, mix(1.0, 0.22, covered));
        }
    }
}
