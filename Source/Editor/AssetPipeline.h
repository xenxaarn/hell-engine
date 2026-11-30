#pragma once
#include <Atomic/Core/Context.h>
#include <Atomic/Graphics/Model.h>
#include <Atomic/Graphics/Material.h>
#include <string>
#include <vector>

namespace Hell
{
struct ImportSettings
{
    float scale = 1.0f;
    bool flipZ = false;
    bool flipV = true;
    bool recalculateNormals = false;
};
struct MeshVertex { Atomic::Vector3 position, normal; Atomic::Vector2 uv; };
struct MeshData
{
    std::vector<MeshVertex> vertices;
    Atomic::BoundingBox bounds;
    unsigned triangles = 0;
    std::string warnings;
};
bool ValidResourceName(const std::string& name);
bool ParseOBJ(const std::string& text, const ImportSettings& settings, MeshData& mesh, std::string& error);
Atomic::SharedPtr<Atomic::Model> BuildModel(Atomic::Context* context, const MeshData& mesh, std::string& error);
bool SaveAsset(const std::string& root, const std::string& relative, const std::string& bytes, bool replace, std::string& error);
bool ImportOBJ(Atomic::Context* context, const std::string& root, const std::string& source,
    const std::string& output, const ImportSettings& settings, std::string& message);
bool ReadImportSettings(const std::string& path, ImportSettings& settings, std::string& source, std::string& output, std::string& error);
bool SaveMaterial(Atomic::Context* context, const std::string& root, const std::string& output,
    Atomic::Material* material, bool replace, std::string& error);
}
