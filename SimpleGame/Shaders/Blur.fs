#version 330 core
in vec2 v_UV;
out vec4 FragColor;
uniform sampler2D u_Source;
uniform vec2 u_Direction;

void main()
{
    vec3 c = texture(u_Source, v_UV).rgb * 0.227027;
    c += (texture(u_Source, v_UV + u_Direction * 1.384615).rgb +
          texture(u_Source, v_UV - u_Direction * 1.384615).rgb) *
         0.316216;
    c += (texture(u_Source, v_UV + u_Direction * 3.230769).rgb +
          texture(u_Source, v_UV - u_Direction * 3.230769).rgb) *
         0.070270;
    FragColor = vec4(c, 1.0);
}
