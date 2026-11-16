#version 330 core
in vec3 v_Normal;
in vec4 v_Color;
in float v_Fog;
flat in float v_Opacity;
flat in float v_FacingSign;
uniform vec4 u_Color;
uniform vec3 u_Emission;
uniform vec2 u_Surface,u_Alpha;
uniform bool u_LinearOutput,u_Unlit,u_DoubleSided;
uniform float u_Daylight;
layout(location=0) out vec4 FragColor;
layout(location=1) out vec4 EmissionColor;
void main()
{
    bool front=(v_FacingSign>0.0)==gl_FrontFacing;
    if(!u_DoubleSided && !front)discard;
    float opacity=u_Color.a*v_Color.a;
    if(u_Alpha.x>0.5 && u_Alpha.x<1.5 && opacity<u_Alpha.y)discard;
    if(u_Alpha.x<1.5)opacity=1.0;
    const float bayer[16]=float[16](0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5);
    ivec2 pixel=ivec2(mod(floor(gl_FragCoord.xy),4.0));
    if(opacity*v_Opacity<(bayer[pixel.x+pixel.y*4]+0.5)/16.0)discard;
    vec3 n=length(v_Normal)>0.0000001?normalize(v_Normal):vec3(0,0,1);
    if(!front)n=-n;
    float diffuse=max(dot(n,normalize(vec3(-0.3,-0.5,1))),0.0);
    float specular=pow(max(dot(n,normalize(vec3(0.1,0.1,1))),0.0),mix(64.0,4.0,clamp(u_Surface.y,0.0,1.0)));
    vec3 base=u_Color.rgb*v_Color.rgb;
    vec3 lit=u_Unlit?base:base*(0.38+0.62*diffuse)*(1.0-0.18*u_Surface.x)+vec3(specular*0.12*u_Surface.x);
    lit=lit*(1.0+0.55*u_Daylight)+vec3(0.075,0.067,0.053)*u_Daylight;
    vec3 glow=u_Emission*(1.0-0.65*u_Daylight);
    lit+=glow*0.25;
    vec3 haze=mix(vec3(0.055,0.105,0.16),vec3(0.60,0.71,0.81),u_Daylight);
    vec3 c=mix(lit,pow(haze,vec3(2.2)),v_Fog*0.6);
    FragColor=vec4(u_LinearOutput?c:pow(max(c,vec3(0)),vec3(1.0/2.2)),1);
    EmissionColor=vec4(glow*(1.0-v_Fog*0.75)*v_Opacity,1);
}
