#pragma once
#include "Renderer.h"
#include <array>

class ModelCache
{
  public:
    enum Kind
    {
        Marine,
        Creature,
        Supply,
        Ruin,
        Fern,
        Rubble,
        Beacon,
        Count
    };

    ModelCache();
    const std::vector<Renderer::ModelVertex>& Get(Kind kind) const;
    const std::wstring& Status() const;

  private:
    std::array<std::vector<Renderer::ModelVertex>, Count> meshes;
    std::wstring status;
    void Generate();
    bool Load(const std::wstring& path);
    bool Save(const std::wstring& path) const;
};
