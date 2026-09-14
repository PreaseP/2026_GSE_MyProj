#version 330 core
layout(location = 0) in vec3 a_Position;
layout(location = 1) in float a_Shade;
layout(location = 2) in vec3 i_Origin;
layout(location = 3) in vec3 i_B;
layout(location = 4) in vec3 i_C;
layout(location = 5) in vec3 i_D;
layout(location = 6) in vec4 i_Color;
uniform bool u_Box;
uniform vec3 u_Offset;
uniform vec2 u_Projection;
out vec3 v_Color;
out float v_Emission;

void main()
{
    vec3 local = u_Box ? a_Position * i_B
                       : mix(mix(vec3(0.0), i_B, a_Position.x), mix(i_D, i_C, a_Position.x), a_Position.y);
    vec3 p = i_Origin + local + u_Offset;
    gl_Position = vec4((p.x - p.y) * u_Projection.x, -(0.5 * (p.x + p.y) - p.z) * u_Projection.y,
                       -(p.x + p.y + p.z) * 0.00005, 1.0);
    v_Color = i_Color.rgb * a_Shade;
    v_Emission = i_Color.a;
}
