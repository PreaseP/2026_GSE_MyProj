#version 330 core
in vec3 v_Color;
in float v_Emission;
layout(location = 0) out vec4 FragColor;
layout(location = 1) out vec4 EmissionColor;
uniform bool u_LinearOutput;

void main()
{
    vec3 c = clamp(v_Color, 0.0, 1.0);
    vec3 linearColor = pow(c, vec3(2.2));
    // Surface color is independent of the HDR bloom intensity.
    FragColor = vec4(u_LinearOutput ? linearColor : c, 1.0);
    EmissionColor = vec4(linearColor * max(v_Emission, 0.0), 1.0);
}
