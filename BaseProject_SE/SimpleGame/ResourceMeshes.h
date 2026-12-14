#pragma once
#include "Renderer.h"
#include <functional>

// Shared immutable GPU data. SceneGraph actors own placement and gameplay state.
class ResourceMeshes
{
  public:
    explicit ResourceMeshes(const std::wstring& directory);
    ~ResourceMeshes();
    bool Ready() const;

    void InvalidateBindings()
    {
        bindingsValid = false;
    }

    ResourceBounds Bounds(const std::string& name) const;
    void Draw(const std::string& name, Vec2 origin, const ResourcePose& pose, Vec2 screenOffset, float viewScale,
              const std::function<void(GLsizei, GLint)>& submit);

  private:
    struct Clip
    {
        unsigned int first = 0, frames = 0;
        float duration = 0;
    };

    struct Mesh
    {
        unsigned int first = 0, count = 0, bones = 0;
        std::map<std::string, Clip> clips;
        ResourceBounds bounds;
    };

    GLuint program = 0, vao = 0, vbo = 0, boneBuffer = 0, boneTexture = 0;
    GLuint textures[3] = {};
    std::map<std::string, Mesh> meshes;
    GLint originLocation = -1, placementLocation = -1, stretchLocation = -1, tintLocation = -1;
    GLint framesLocation = -1, blendLocation = -1, shadowLocation = -1, windLocation = -1, viewScaleLocation = -1;
    bool ready = false;
    bool bindingsValid = false;
    unsigned int shadowStamp = 0;
};
