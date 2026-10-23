#version 330 core
layout(location=0) in vec3 a_Position;
layout(location=1) in vec3 a_Normal;
layout(location=2) in vec4 a_Joints;
layout(location=3) in vec4 a_Weights;
layout(location=4) in vec4 a_Color;
layout(location=6) in mat4 i_Model;
layout(location=10) in float i_Bones;
layout(location=11) in vec3 i_Minimum;
layout(location=12) in vec3 i_Maximum;
uniform samplerBuffer u_Joints;
uniform vec2 u_Projection, u_Camera;
uniform bool u_RevealEnabled;
uniform vec3 u_RevealFocus;
uniform bool u_PointerReveal;
uniform vec3 u_PointerRay;
out vec3 v_Normal;
out vec4 v_Color;
out float v_Fog;
flat out float v_Opacity;
flat out float v_FacingSign;
mat4 joint(int index)
{
    int at = (int(i_Bones) + index) * 4;
    return mat4(texelFetch(u_Joints,at),texelFetch(u_Joints,at+1),texelFetch(u_Joints,at+2),texelFetch(u_Joints,at+3));
}
float coverage(vec3 focus,vec3 minimum,vec3 maximum)
{
    vec3 entry=minimum-focus,exit=maximum-focus;
    float first=max(entry.x,max(entry.y,entry.z)),last=min(exit.x,min(exit.y,exit.z));
    return smoothstep(-10.0,0.0,last-max(first,0.0))*smoothstep(-8.0,0.0,last);
}
void main()
{
    mat4 skin=mat4(1.0);
    if(i_Bones>=0.0)
        skin=joint(int(a_Joints.x))*a_Weights.x+joint(int(a_Joints.y))*a_Weights.y+
             joint(int(a_Joints.z))*a_Weights.z+joint(int(a_Joints.w))*a_Weights.w;
    mat4 model=i_Model*skin;
    vec3 p=(model*vec4(a_Position,1.0)).xyz-vec3(u_Camera,0.0);
    gl_Position=vec4((p.x-p.y)*u_Projection.x,-(0.5*(p.x+p.y)-p.z)*u_Projection.y,-(p.x+p.y+p.z)*0.00005,1.0);
    mat3 normal=mat3(model);
    v_FacingSign=determinant(normal)>=0.0?1.0:-1.0;
    v_Normal=abs(determinant(normal))>0.0000001?transpose(inverse(normal))*a_Normal:normal*a_Normal;
    v_Color=a_Color;
    v_Fog=smoothstep(650.0,2100.0,length(p.xy));
    v_Opacity=1.0;
    if(u_PointerReveal && all(greaterThan(i_Maximum,i_Minimum)))
    {
        float c=coverage(u_PointerRay,i_Minimum-vec3(u_Camera,0),i_Maximum-vec3(u_Camera,0));
        v_Opacity=mix(1.0,0.22,c);
    }
    if(u_RevealEnabled && all(greaterThan(i_Maximum,i_Minimum)))
    {
        vec3 minimum=i_Minimum-vec3(u_Camera,0.0),maximum=i_Maximum-vec3(u_Camera,0.0);
        vec2 focusScreen=vec2(u_RevealFocus.x-u_RevealFocus.y,0.5*(u_RevealFocus.x+u_RevealFocus.y)-u_RevealFocus.z);
        vec2 lower=vec2(minimum.x-maximum.y,0.5*(minimum.x+minimum.y)-maximum.z);
        vec2 upper=vec2(maximum.x-minimum.y,0.5*(maximum.x+maximum.y)-minimum.z);
        if(all(greaterThanEqual(focusScreen,lower-vec2(32.0,24.0))) && all(lessThanEqual(focusScreen,upper+vec2(32.0,64.0))))
        {
            float c=coverage(u_RevealFocus+vec3(0,0,6),minimum,maximum);
            c=max(c,coverage(u_RevealFocus+vec3(0,0,18),minimum,maximum));
            c=max(c,coverage(u_RevealFocus+vec3(0,0,32),minimum,maximum));
            c=max(c,coverage(u_RevealFocus+vec3(-6,6,18),minimum,maximum));
            c=max(c,coverage(u_RevealFocus+vec3(6,-6,18),minimum,maximum));
            v_Opacity=min(v_Opacity,mix(1.0,0.22,c));
        }
    }
}
