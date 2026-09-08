#pragma once
#include <vector>
#include "Dependencies/glew.h"
struct Point { double x, y, z; Point(double X=0, double Y=0, double Z=0):x(X),y(Y),z(Z){} };
struct Color {
    float r,g,b,emission;
    Color(float R,float G,float B,float E=0):r(R),g(G),b(B),emission(E){}
    Color operator*(float s) const {return Color(r*s,g*s,b*s,emission);}
    Color Glow(float strength) const {return Color(r,g,b,strength);}
};
class Renderer {
public:
    Renderer(int width,int height);
    ~Renderer();
    bool IsInitialized() const {return program != 0 && vao != 0 && vbo != 0;}
    void Resize(int width,int height);
    void Begin(double cameraX,double cameraY,float zoom);
    void Quad(Point a,Point b,Point c,Point d,Color color);
    void Box(double x,double y,double z,double w,double d,double h,Color color);
    void Flush();
    void Present();
    void TogglePostProcessing() { postEnabled = !postEnabled; }
    void ToggleBloom() { bloomEnabled = !bloomEnabled; }
    void ToggleVignette() { vignetteEnabled = !vignetteEnabled; }
    void ToggleEdgeBlur() { edgeBlurEnabled = !edgeBlurEnabled; }
    void AdjustExposure(float delta);
    bool PostProcessingActive() const { return postEnabled && targetsReady; }
    bool BloomEnabled() const { return bloomEnabled; }
    bool VignetteEnabled() const { return vignetteEnabled; }
    bool EdgeBlurEnabled() const { return edgeBlurEnabled; }
    float Exposure() const { return exposure; }
    int Width() const {return width;}
    int Height() const {return height;}
private:
    struct Vertex {float x,y,z,r,g,b,emission;};
    Vertex Project(Point p,Color color) const;
    void CreateTargets();
    void DeleteTargets();
    GLuint Blur(int firstTarget, GLuint source, int passes);
    GLuint program=0,vao=0,vbo=0;
    GLuint blurProgram=0,postProgram=0,screenVao=0,depthBuffer=0;
    GLuint framebuffers[5]={},textures[5]={};
    GLuint emissionTexture=0;
    GLint linearLocation=-1,blurSource=-1,blurDirection=-1;
    GLint postScene=-1,postBloom=-1,postBlur=-1,postExposure=-1,postEffects=-1;
    bool targetsReady=false,postEnabled=true,bloomEnabled=true,vignetteEnabled=true,edgeBlurEnabled=true;
    float exposure=1.1f;
    int halfWidth=1,halfHeight=1;
    int width=1,height=1;
    double cameraX=0,cameraY=0;
    float zoom=1;
    std::vector<Vertex> vertices;
};
