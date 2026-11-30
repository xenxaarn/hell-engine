#pragma once
#include "AssetPipeline.h"
#include "SceneDocument.h"
#include <Atomic/Graphics/Texture2D.h>
#include <Atomic/Graphics/Camera.h>
#include <Atomic/Graphics/Viewport.h>
#include <Atomic/Graphics/StaticModel.h>

namespace Hell
{
class AssetWorkspace
{
public:
    explicit AssetWorkspace(Atomic::Context* context);
    ~AssetWorkspace();
    void SetRoot(const Atomic::String& root) { root_=root; }
    void Select(const Atomic::String& relative, Atomic::String& status);
    void Draw(SceneDocument& document, Atomic::String& status);
    void NewMaterial(Atomic::String& status);
    void ShowImporter(Atomic::String& status) { if (materialDirty_) status="Save or discard material edits before importing."; else importer_=true; }
    bool ConsumeRefresh() { bool v=refresh_; refresh_=false; return v; }
    bool SaveConfirmed(Atomic::String& status) { return !materialDirty_ || Save(status,true); }
    bool IsDirty() const { return materialDirty_; }
    bool IsMaterial(const Atomic::String& relative) const { return relative==selected_ && material_.NotNull(); }
private:
    void Activate(const Atomic::String& relative, Atomic::String& status);
    void DrawPreview();
    void DrawImporter(Atomic::String& status);
    void SetupPreview(Atomic::Model* model, Atomic::Material* material);
    bool Save(Atomic::String& status, bool replace);
    Atomic::Context* context_;
    Atomic::String root_, selected_, pending_;
    Atomic::SharedPtr<Atomic::Material> material_;
    Atomic::SharedPtr<Atomic::Model> model_;
    Atomic::SharedPtr<Atomic::Texture2D> image_, renderTexture_;
    Atomic::SharedPtr<Atomic::Scene> previewScene_;
    Atomic::SharedPtr<Atomic::Node> previewCamera_;
    Atomic::SharedPtr<Atomic::Viewport> previewViewport_;
    Atomic::StaticModel* previewModel_ = nullptr;
    Atomic::CustomGeometry* previewCube_ = nullptr;
    Atomic::Vector3 previewCenter_;
    float previewDistance_=4, previewYaw_=30, previewPitch_=20;
    bool materialDirty_=false, importer_=false, refresh_=false, newPending_=false;
    char materialOutput_[1024]="Materials/NewMaterial.xml";
    char textureName_[1024]={};
    char source_[1024]={};
    char modelOutput_[1024]="Models/Imported.mdl";
    ImportSettings importSettings_;
};
}
