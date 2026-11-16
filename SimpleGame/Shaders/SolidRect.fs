#version 330 core
in vec3 v_Color;
in float v_Emission;
in float v_Fog;
flat in float v_Opacity;
layout(location = 0) out vec4 FragColor;
layout(location = 1) out vec4 EmissionColor;
uniform bool u_LinearOutput;
uniform float u_Daylight;

void main()
{
    // Ordered screen-door transparency preserves depth and the existing instanced batches.
    // The same screen pattern cuts through every surface of a faded building.
    const float bayer[16] =
        float[16](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, 6.0, 3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0);
    ivec2 pixel = ivec2(mod(floor(gl_FragCoord.xy), 4.0));
    float threshold = (bayer[pixel.x + pixel.y * 4] + 0.5) / 16.0;
    if (v_Opacity < threshold)
    {
        discard;
    }

    vec3 surface = v_Color * (1.0 + 0.45 * u_Daylight) + vec3(0.21, 0.19, 0.16) * u_Daylight;
    vec3 haze = mix(vec3(0.055, 0.105, 0.16), vec3(0.60, 0.71, 0.81), u_Daylight);
    vec3 c = clamp(mix(surface, haze, v_Fog * 0.6), 0.0, 1.0);
    vec3 linearColor = pow(c, vec3(2.2));
    // Surface color is independent of the HDR bloom intensity.
    FragColor = vec4(u_LinearOutput ? linearColor : c, 1.0);
    float glow = max(v_Emission, 0.0) * (1.0 - 0.65 * u_Daylight);
    EmissionColor = vec4(linearColor * glow * (1.0 - v_Fog * 0.75) * v_Opacity, 1.0);
}
