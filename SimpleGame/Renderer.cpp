#include "stdafx.h"
#include "Renderer.h"
#include <fstream>
#include <sstream>
#include <iostream>
#include <cstddef>
#include <string>
#include <algorithm>
#include <cmath>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
namespace {
std::string LoadShader(const char* name) {
    wchar_t path[32768];
    DWORD length=GetModuleFileNameW(nullptr,path,32768);
    if (!length || length>=32768) return {};
    std::wstring base(path,length);
    base=base.substr(0,base.find_last_of(L"\\/")+1);
    std::wstring fileName;
    for (const char* p=name;*p;++p) fileName+=static_cast<wchar_t>(*p);
    // Prefer deployed shaders; also support launching pre-existing output layouts.
    for (int level=0;level<4;++level) {
        for (const auto& suffix : {std::wstring(L"Shaders/"),std::wstring(L"SimpleGame/Shaders/")}) {
            std::ifstream file((base+suffix+fileName).c_str(),std::ios::binary);
            if (file) {std::ostringstream content;content<<file.rdbuf();return content.str();}
        }
        base+=L"../";
    }
    std::cerr<<u8"셰이더 파일을 찾을 수 없습니다: "<<name<<"\n"; return {};
}
GLuint Compile(GLenum type,const std::string& source) {
    if (source.empty()) return 0;
    GLuint shader=glCreateShader(type);
    if (!shader) return 0;
    const char* text=source.c_str();glShaderSource(shader,1,&text,nullptr);glCompileShader(shader);
    GLint ok=0;glGetShaderiv(shader,GL_COMPILE_STATUS,&ok);
    if (!ok) {char log[4096]={};glGetShaderInfoLog(shader,sizeof(log),nullptr,log);std::cerr<<log<<"\n";glDeleteShader(shader);return 0;}
    return shader;
}
GLuint BuildProgram(const char* vertexFile,const char* fragmentFile) {
    GLuint vs=Compile(GL_VERTEX_SHADER,LoadShader(vertexFile));
    GLuint fs=Compile(GL_FRAGMENT_SHADER,LoadShader(fragmentFile));
    if(!vs || !fs){if(vs)glDeleteShader(vs);if(fs)glDeleteShader(fs);return 0;}
    GLuint result=glCreateProgram();
    if(result){glAttachShader(result,vs);glAttachShader(result,fs);glLinkProgram(result);}
    glDeleteShader(vs);glDeleteShader(fs);
    if(!result)return 0;
    GLint ok=0;glGetProgramiv(result,GL_LINK_STATUS,&ok);
    if(!ok){char log[4096]={};glGetProgramInfoLog(result,sizeof(log),nullptr,log);std::cerr<<fragmentFile<<": "<<log<<"\n";glDeleteProgram(result);return 0;}
    return result;
}
}
Renderer::Renderer(int w,int h) {
    Resize(w,h);
    GLuint vs=Compile(GL_VERTEX_SHADER,LoadShader("SolidRect.vs"));
    GLuint fs=Compile(GL_FRAGMENT_SHADER,LoadShader("SolidRect.fs"));
    if (!vs || !fs) {if(vs)glDeleteShader(vs);if(fs)glDeleteShader(fs);return;}
    program=glCreateProgram();
    if(program) {glAttachShader(program,vs);glAttachShader(program,fs);glLinkProgram(program);}
    glDeleteShader(vs);glDeleteShader(fs);
    if(!program)return;
    GLint ok=0;glGetProgramiv(program,GL_LINK_STATUS,&ok);
    if(!ok){char log[4096]={};glGetProgramInfoLog(program,sizeof(log),nullptr,log);std::cerr<<log<<"\n";glDeleteProgram(program);program=0;return;}
    glGenVertexArrays(1,&vao);glGenBuffers(1,&vbo);
    glBindVertexArray(vao);glBindBuffer(GL_ARRAY_BUFFER,vbo);
    glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),nullptr);
    glEnableVertexAttribArray(1);glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,r)));
    glEnableVertexAttribArray(2);glVertexAttribPointer(2,1,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,emission)));
    glBindVertexArray(0);vertices.reserve(180000);
    linearLocation=glGetUniformLocation(program,"u_LinearOutput");
    blurProgram=BuildProgram("Fullscreen.vs","Blur.fs");
    postProgram=BuildProgram("Fullscreen.vs","PostProcess.fs");
    if(blurProgram && postProgram) {
        glGenVertexArrays(1,&screenVao);
        blurSource=glGetUniformLocation(blurProgram,"u_Source");
        blurDirection=glGetUniformLocation(blurProgram,"u_Direction");
        postScene=glGetUniformLocation(postProgram,"u_Scene");
        postBloom=glGetUniformLocation(postProgram,"u_Bloom");
        postBlur=glGetUniformLocation(postProgram,"u_Blur");
        postExposure=glGetUniformLocation(postProgram,"u_Exposure");
        postEffects=glGetUniformLocation(postProgram,"u_Effects");
        CreateTargets();
    } else std::cerr<<u8"후처리 셰이더 초기화 실패: 기본 렌더링으로 표시합니다.\n";
}
Renderer::~Renderer(){
    DeleteTargets();
    if(screenVao)glDeleteVertexArrays(1,&screenVao);
    if(blurProgram)glDeleteProgram(blurProgram);if(postProgram)glDeleteProgram(postProgram);
    if(vbo)glDeleteBuffers(1,&vbo);if(vao)glDeleteVertexArrays(1,&vao);if(program)glDeleteProgram(program);
}
void Renderer::Resize(int w,int h){
    const int newWidth=w>0?w:1,newHeight=h>0?h:1;
    const bool changed=width!=newWidth || height!=newHeight;
    width=newWidth;height=newHeight;
    if(changed && blurProgram && postProgram)CreateTargets();
    glViewport(0,0,width,height);
}
void Renderer::DeleteTargets(){
    targetsReady=false;
    glDeleteFramebuffers(5,framebuffers);glDeleteTextures(5,textures);
    if(emissionTexture)glDeleteTextures(1,&emissionTexture);
    emissionTexture=0;
    if(depthBuffer)glDeleteRenderbuffers(1,&depthBuffer);
    for(int i=0;i<5;++i){framebuffers[i]=0;textures[i]=0;}depthBuffer=0;
}
void Renderer::CreateTargets(){
    DeleteTargets();
    GLint textureLimit=0,depthLimit=0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE,&textureLimit);glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE,&depthLimit);
    if(width>textureLimit || height>textureLimit || width>depthLimit || height>depthLimit || !screenVao){
        std::cerr<<u8"후처리 대상 크기를 지원하지 않아 기본 렌더링을 사용합니다.\n";return;
    }
    halfWidth=(width+1)/2;halfHeight=(height+1)/2;
    glGenFramebuffers(5,framebuffers);glGenTextures(5,textures);glGenRenderbuffers(1,&depthBuffer);
    glBindRenderbuffer(GL_RENDERBUFFER,depthBuffer);
    glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT24,width,height);
    bool complete=depthBuffer!=0;
    glActiveTexture(GL_TEXTURE0);
    // Emission shares scene depth, so hidden neon is excluded from bloom.
    glGenTextures(1,&emissionTexture);
    if(!emissionTexture)complete=false;
    else {
        glBindTexture(GL_TEXTURE_2D,emissionTexture);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA16F,width,height,0,GL_RGBA,GL_FLOAT,nullptr);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    }
    for(int i=0;i<5;++i){
        if(!framebuffers[i] || !textures[i]){complete=false;break;}
        glBindTexture(GL_TEXTURE_2D,textures[i]);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA16F,i==0?width:halfWidth,i==0?height:halfHeight,0,GL_RGBA,GL_FLOAT,nullptr);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glBindFramebuffer(GL_FRAMEBUFFER,framebuffers[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,textures[i],0);
        if(i==0){
            glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,depthBuffer);
            glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT1,GL_TEXTURE_2D,emissionTexture,0);
            const GLenum outputs[]={GL_COLOR_ATTACHMENT0,GL_COLOR_ATTACHMENT1};
            glDrawBuffers(2,outputs);
        } else glDrawBuffer(GL_COLOR_ATTACHMENT0);
        if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){complete=false;break;}
    }
    glBindFramebuffer(GL_FRAMEBUFFER,0);glBindTexture(GL_TEXTURE_2D,0);glBindRenderbuffer(GL_RENDERBUFFER,0);
    if(!complete){DeleteTargets();std::cerr<<u8"HDR 렌더 버퍼 생성 실패: 기본 렌더링으로 표시합니다.\n";return;}
    targetsReady=true;
}
void Renderer::AdjustExposure(float delta){exposure=(std::max)(.25f,(std::min)(3.0f,exposure+delta));}
void Renderer::Begin(double x,double y,float scale){
    cameraX=x;cameraY=y;zoom=scale;vertices.clear();
    glBindFramebuffer(GL_FRAMEBUFFER,PostProcessingActive()?framebuffers[0]:0);
    glViewport(0,0,width,height);glDisable(GL_FRAMEBUFFER_SRGB);
    if(PostProcessingActive()){
        const GLfloat background[]={std::pow(.018f,2.2f),std::pow(.025f,2.2f),std::pow(.055f,2.2f),1};
        const GLfloat noEmission[]={0,0,0,1};
        glClearBufferfv(GL_COLOR,0,background);glClearBufferfv(GL_COLOR,1,noEmission);
        glClear(GL_DEPTH_BUFFER_BIT);
    } else {
        glClearColor(.018f,.025f,.055f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    }
    glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);glDisable(GL_BLEND);glDisable(GL_CULL_FACE);
}
Renderer::Vertex Renderer::Project(Point p,Color c) const {
    const double x=p.x-cameraX,y=p.y-cameraY;
    return {static_cast<float>((x-y)*zoom*2/width),static_cast<float>(-(.5*(x+y)-p.z)*zoom*2/height),
        static_cast<float>(-(x+y+p.z)*.00005),c.r,c.g,c.b,c.emission};
}
void Renderer::Quad(Point a,Point b,Point c,Point d,Color color){
    Vertex A=Project(a,color),B=Project(b,color),C=Project(c,color),D=Project(d,color);
    vertices.insert(vertices.end(),{A,B,C,A,C,D});
}
void Renderer::Box(double x,double y,double z,double w,double d,double h,Color color){
    Quad({x+w,y,z},{x+w,y+d,z},{x+w,y+d,z+h},{x+w,y,z+h},color*.64f);
    Quad({x,y+d,z},{x+w,y+d,z},{x+w,y+d,z+h},{x,y+d,z+h},color*.82f);
    Quad({x,y,z+h},{x+w,y,z+h},{x+w,y+d,z+h},{x,y+d,z+h},color);
}
void Renderer::Flush(){
    if(vertices.empty() || !IsInitialized())return;
    glUseProgram(program);glBindVertexArray(vao);glBindBuffer(GL_ARRAY_BUFFER,vbo);
    glUniform1i(linearLocation,PostProcessingActive()?1:0);
    glBufferData(GL_ARRAY_BUFFER,vertices.size()*sizeof(Vertex),vertices.data(),GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES,0,static_cast<GLsizei>(vertices.size()));glBindVertexArray(0);glUseProgram(0);
}
GLuint Renderer::Blur(int firstTarget,GLuint source,int passes){
    glUseProgram(blurProgram);glUniform1i(blurSource,0);
    glViewport(0,0,halfWidth,halfHeight);
    for(int pass=0;pass<passes;++pass){
        const int target=firstTarget+(pass%2);
        glBindFramebuffer(GL_FRAMEBUFFER,framebuffers[target]);
        glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,source);
        glUniform2f(blurDirection,pass%2==0?1.0f/halfWidth:0,pass%2==1?1.0f/halfHeight:0);
        glDrawArrays(GL_TRIANGLES,0,3);source=textures[target];
    }
    return source;
}
void Renderer::Present(){
    if(!PostProcessingActive())return;
    glDisable(GL_DEPTH_TEST);glDisable(GL_BLEND);glBindVertexArray(screenVao);
    const GLuint bloom=bloomEnabled?Blur(1,emissionTexture,8):emissionTexture;
    const GLuint softScene=edgeBlurEnabled?Blur(3,textures[0],4):textures[0];
    glBindFramebuffer(GL_FRAMEBUFFER,0);glViewport(0,0,width,height);
    glUseProgram(postProgram);
    glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,textures[0]);
    glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,bloom);
    glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,softScene);
    glUniform1i(postScene,0);glUniform1i(postBloom,1);glUniform1i(postBlur,2);
    glUniform1f(postExposure,exposure);
    glUniform3f(postEffects,bloomEnabled?1.0f:0.0f,vignetteEnabled?1.0f:0.0f,edgeBlurEnabled?1.0f:0.0f);
    glDrawArrays(GL_TRIANGLES,0,3);
    // Return to the default framebuffer and fixed-function state for the Korean HUD.
    for(int unit=2;unit>=0;--unit){glActiveTexture(GL_TEXTURE0+unit);glBindTexture(GL_TEXTURE_2D,0);}
    glBindVertexArray(0);glUseProgram(0);
}
