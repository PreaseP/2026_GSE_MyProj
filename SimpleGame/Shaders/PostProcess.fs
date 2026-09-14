#version 330 core
in vec2 v_UV;
out vec4 FragColor;
uniform sampler2D u_Scene;
uniform sampler2D u_Bloom;
uniform sampler2D u_Blur;
uniform float u_Exposure;
uniform vec3 u_Effects; // bloom, vignette, edge blur

vec3 toneMap(vec3 c)
{
    return clamp((c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14), 0.0, 1.0);
}

void main()
{
    vec2 p = abs(v_UV * 2.0 - 1.0);
    // Rectangular falloff follows all four edges, including wide windows.
    float edge = pow(pow(p.x, 4.0) + pow(p.y, 4.0), 0.25);
    float blurAmount = smoothstep(0.48, 1.10, edge) * 0.78 * u_Effects.z;
    vec3 hdr = mix(texture(u_Scene, v_UV).rgb, texture(u_Blur, v_UV).rgb, blurAmount);
    hdr += texture(u_Bloom, v_UV).rgb * 0.55 * u_Effects.x;
    vec3 mapped = toneMap(hdr * u_Exposure);
    mapped *= 1.0 - smoothstep(0.38, 1.20, edge) * 0.40 * u_Effects.y;
    // Default framebuffer receives gamma-encoded SDR; no HDR monitor required.
    FragColor = vec4(pow(mapped, vec3(1.0 / 2.2)), 1.0);
}
