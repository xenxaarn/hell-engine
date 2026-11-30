#include "AssetWorkspace.h"
#include <Atomic/Graphics/RenderSurface.h>
#include <Atomic/Graphics/Graphics.h>
#include <Atomic/Graphics/Technique.h>
#include <Atomic/IO/File.h>
#include <imgui.h>
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace Hell
{
using namespace Atomic;
AssetWorkspace::AssetWorkspace(Context* context) : context_(context)
{
    previewScene_=new Scene(context); previewScene_->SetUpdateEnabled(false); previewScene_->CreateComponent<Octree>();
    auto* zone=previewScene_->CreateComponent<Zone>(); zone->SetBoundingBox(BoundingBox(-1e8f,1e8f)); zone->SetAmbientColor(Color(0.35f,0.35f,0.4f)); zone->SetFogColor(Color(0.055f,0.065f,0.08f)); zone->SetFogStart(1e7f); zone->SetFogEnd(1e8f);
    auto* light=previewScene_->CreateChild("Preview light"); light->SetDirection(Vector3(0.4f,-1,0.6f)); light->CreateComponent<Light>()->SetLightType(LIGHT_DIRECTIONAL);
    auto* object=previewScene_->CreateChild("Preview"); previewModel_=object->CreateComponent<StaticModel>();
    auto* box=previewScene_->CreateChild("Material swatch"); AddBoxGeometry(box,context->GetSubsystem<ResourceCache>()); previewCube_=box->GetComponent<CustomGeometry>();
    previewCamera_=new Node(context); auto* camera=previewCamera_->CreateComponent<Camera>(); camera->SetFarClip(1e8f); camera->SetNearClip(0.001f);
    previewViewport_=new Viewport(context,previewScene_,camera); renderTexture_=new Texture2D(context); renderTexture_->SetNumLevels(1);
    renderTexture_->SetSize(256,256,Graphics::GetRGBFormat(),TEXTURE_RENDERTARGET); renderTexture_->SetFilterMode(FILTER_BILINEAR);
    renderTexture_->GetRenderSurface()->SetViewport(0,previewViewport_); renderTexture_->GetRenderSurface()->SetUpdateMode(SURFACE_UPDATEALWAYS);
    SetupPreview(nullptr,nullptr);
}
AssetWorkspace::~AssetWorkspace()
{
    if (renderTexture_ && renderTexture_->GetRenderSurface()) renderTexture_->GetRenderSurface()->SetViewport(0,nullptr);
}
void AssetWorkspace::SetupPreview(Model* model, Material* material)
{
    previewModel_->SetModel(model); previewModel_->SetMaterial(material ? material : context_->GetSubsystem<ResourceCache>()->GetResource<Material>("Materials/DefaultGrey.xml"));
    previewModel_->SetEnabled(model!=nullptr); previewCube_->SetEnabled(!model && material);
    if (material) previewCube_->SetMaterial(material);
    const BoundingBox bounds=model ? model->GetBoundingBox() : BoundingBox(-0.5f,0.5f);
    previewCenter_=bounds.Center(); previewDistance_=std::max(0.05f,bounds.Size().Length()*1.5f); previewYaw_=30; previewPitch_=20;
}
void AssetWorkspace::Select(const String& relative, String& status)
{
    if (relative==selected_ && !importer_) return;
    if (materialDirty_) { pending_=relative; newPending_=false; return; }
    Activate(relative,status);
}
void AssetWorkspace::NewMaterial(String& status)
{
    if (materialDirty_) { pending_.Clear(); newPending_=true; return; }
    Activate(String::EMPTY,status);
    material_=context_->GetSubsystem<ResourceCache>()->GetResource<Material>("Materials/DefaultGrey.xml")->Clone();
    std::snprintf(materialOutput_,sizeof(materialOutput_),"Materials/NewMaterial.xml"); textureName_[0]=0;
    materialDirty_=true; SetupPreview(nullptr,material_); status="New material is staged. Save it inside the mounted resource root.";
}
void AssetWorkspace::Activate(const String& relative, String& status)
{
    selected_=relative; material_.Reset(); model_.Reset(); image_.Reset(); materialDirty_=false; importer_=false; textureName_[0]=0;
    auto* cache=context_->GetSubsystem<ResourceCache>(); const String extension=GetExtension(relative);
    if (!relative.Empty())
    {
        char* actual=realpath(cache->GetResourceFileName(relative).CString(),nullptr);
        char* requested=realpath((root_+"/"+relative).CString(),nullptr);
        const bool matches=actual && requested && std::strcmp(actual,requested)==0;
        free(actual); free(requested);
        if (!matches) { SetupPreview(nullptr,nullptr); status="Asset is masked by CoreData or cannot be resolved. Rename the project asset."; return; }
    }
    if (extension==".mdl") model_=cache->GetResource<Model>(relative);
    else if (extension==".png" || extension==".jpg" || extension==".jpeg" || extension==".dds" || extension==".tga" || extension==".bmp") image_=cache->GetResource<Texture2D>(relative);
    else if (extension==".xml" && !relative.Empty())
    {
        File file(context_,root_+"/"+relative,FILE_READ); XMLFile xml(context_);
        if (file.IsOpen() && file.GetSize()<=4*1024*1024 && xml.Load(file) && xml.GetRoot().GetName()=="material")
        {
            Material* original=cache->GetResource<Material>(relative);
            if (original)
            {
                material_=original->Clone(); std::snprintf(materialOutput_,sizeof(materialOutput_),"%s",relative.CString());
                if (Texture* texture=material_->GetTexture(TU_DIFFUSE)) std::snprintf(textureName_,sizeof(textureName_),"%s",texture->GetName().CString());
            }
        }
    }
    SetupPreview(model_,material_);
    if ((extension==".mdl" && !model_) || ((extension==".png" || extension==".jpg") && !image_)) status="Asset could not be loaded. See the engine log.";
}
void AssetWorkspace::DrawPreview()
{
    const float size=std::max(32.0f,std::min(210.0f,std::min(ImGui::GetContentRegionAvail().x,ImGui::GetContentRegionAvail().y-30)));
    if (image_)
    {
        const float ratio=static_cast<float>(image_->GetWidth())/std::max(1,image_->GetHeight());
        ImGui::Image(image_,ImVec2(ratio>1 ? size : size*ratio,ratio>1 ? size/ratio : size));
        ImGui::TextDisabled("%d x %d",image_->GetWidth(),image_->GetHeight()); return;
    }
    if (!model_ && !material_) return;
    const Quaternion rotation(previewPitch_,previewYaw_,0);
    previewCamera_->SetPosition(previewCenter_ - rotation*Vector3::FORWARD*previewDistance_); previewCamera_->SetRotation(rotation);
    ImGui::Image(renderTexture_,ImVec2(size,size));
    if (ImGui::IsItemHovered())
    {
        const auto& io=ImGui::GetIO();
        if (ImGui::IsMouseDown(1)) { previewYaw_+=io.MouseDelta.x*0.5f; previewPitch_=Clamp(previewPitch_+io.MouseDelta.y*0.5f,-89.0f,89.0f); }
        previewDistance_=Clamp(previewDistance_*(1-io.MouseWheel*0.1f),0.005f,1e7f);
    }
    ImGui::TextDisabled("RMB orbit / wheel zoom");
}
bool AssetWorkspace::Save(String& status, bool replace)
{
    std::string error;
    if (!SaveMaterial(context_,root_.CString(),materialOutput_,material_,replace,error)) { status=error.c_str(); return false; }
    materialDirty_=false; selected_=materialOutput_; refresh_=true; status="Material saved. Asset file writes are separate from scene undo."; return true;
}
void AssetWorkspace::DrawImporter(String& status)
{
    ImGui::TextUnformatted("Import static OBJ");
    ImGui::SameLine();
    if (ImGui::Button("Import OBJ"))
    {
        std::string message;
        if (ImportOBJ(context_,root_.CString(),source_,modelOutput_,importSettings_,message))
        { refresh_=true; Activate(modelOutput_,status); }
        status=message.c_str();
    }
    ImGui::TextWrapped("Positions, normals, UVs and convex planar polygons. One mesh; no animation or MTL import. Existing outputs are never overwritten.");
    ImGui::SetNextItemWidth(-1); ImGui::InputTextWithHint("##OBJSource","Absolute source OBJ path",source_,sizeof(source_));
    ImGui::SetNextItemWidth(-1); ImGui::InputTextWithHint("##ModelOutput","Models/Name.mdl",modelOutput_,sizeof(modelOutput_));
    ImGui::SetNextItemWidth(100); ImGui::InputFloat("Scale",&importSettings_.scale);
    ImGui::Checkbox("Reflect Z (handedness)",&importSettings_.flipZ); ImGui::SameLine(); ImGui::Checkbox("Flip UV V",&importSettings_.flipV);
    ImGui::Checkbox("Recalculate flat normals",&importSettings_.recalculateNormals);

}
void AssetWorkspace::Draw(SceneDocument& document, String& status)
{
    if (!ImGui::Begin("Asset details")) { ImGui::End(); return; }
    if (!pending_.Empty() || newPending_)
    {
        ImGui::TextWrapped("This material has unsaved edits. Save or discard before switching assets.");
        bool proceed=false;
        if (ImGui::Button("Save edits")) proceed=Save(status,true);
        ImGui::SameLine(); if (ImGui::Button("Discard edits")) proceed=true;
        ImGui::SameLine(); if (ImGui::Button("Keep editing")) { pending_.Clear(); newPending_=false; }
        if (proceed) { String next=pending_; const bool makeNew=newPending_; pending_.Clear(); newPending_=false; materialDirty_=false; if (makeNew) NewMaterial(status); else Activate(next,status); }
    }
    if (root_.Empty()) { ImGui::TextWrapped("Mount a Resources folder in Assets to preview, import or edit project assets."); ImGui::End(); return; }
    if (importer_) { DrawImporter(status); ImGui::End(); return; }
    ImGui::TextUnformatted(selected_.Empty() ? (material_ ? "New material" : "Select a project asset") : selected_.CString());
    if (materialDirty_) { ImGui::SameLine(); ImGui::TextColored(ImVec4(1,.75f,.3f,1),"Unsaved asset"); }
    const bool split=(model_ || material_ || image_) && ImGui::GetContentRegionAvail().x>420;
    if (split) ImGui::BeginChild("Asset preview",ImVec2(190,0));
    DrawPreview();
    if (split) { ImGui::EndChild(); ImGui::SameLine(); ImGui::BeginChild("Asset properties",ImVec2(0,0)); }
    if (model_)
    {
        ImGui::Text("Geometries: %u",model_->GetNumGeometries());
        ImGui::TextWrapped("Bounds: %s",model_->GetBoundingBox().Size().ToString().CString());
        if (ImGui::Button("Add model to scene"))
        {
            document.FinishEdit(); document.BeginEdit(); auto* node=document.GetScene()->CreateChild(GetFileName(selected_));
            auto* object=node->CreateComponent<StaticModel>(); object->SetModel(model_); object->SetMaterial(context_->GetSubsystem<ResourceCache>()->GetResource<Material>("Materials/DefaultGrey.xml"));
            const unsigned id=node->GetID(); document.FinishEdit(); document.Select(id); status="Model added. Ctrl+Z to undo.";
        }
    }
    else if (material_)
    {
        if (ImGui::Button("Save material"))
        {
            if (context_->GetSubsystem<FileSystem>()->Exists(root_+"/"+materialOutput_)) ImGui::OpenPopup("Replace material?"); else Save(status,false);
        }
        ImGui::SameLine(); if (ImGui::Button("Discard / reload")) { if (selected_.Empty()) { materialDirty_=false; NewMaterial(status); } else Activate(selected_,status); }
        ImGui::SetNextWindowSize(ImVec2(440,180),ImGuiCond_Appearing);
        ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x*0.5f,ImGui::GetIO().DisplaySize.y*0.5f),ImGuiCond_Appearing,ImVec2(0.5f,0.5f));
        if (ImGui::BeginPopupModal("Replace material?",nullptr,ImGuiWindowFlags_NoResize))
        { ImGui::TextWrapped("%s",materialOutput_); ImGui::TextWrapped("Replace this material file? This cannot be undone with scene undo."); if (ImGui::Button("Replace")) { Save(status,true); ImGui::CloseCurrentPopup(); } ImGui::SameLine(); if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup(); ImGui::EndPopup(); }
        ImGui::BeginDisabled(materialDirty_ || selected_.Empty());
        if (ImGui::Button("Assign saved material (slot 0)"))
        {
            Node* node=document.GetSelection();
            StaticModel* staticModel=node ? node->GetComponent<StaticModel>() : nullptr;
            CustomGeometry* custom=node ? node->GetComponent<CustomGeometry>() : nullptr;
            Material* saved=context_->GetSubsystem<ResourceCache>()->GetResource<Material>(selected_);
            if (saved && (staticModel || custom))
            {
                document.FinishEdit(); document.BeginEdit();
                const bool assigned=staticModel ? staticModel->SetMaterial(0,saved) : custom->SetMaterial(0,saved);
                document.FinishEdit(); status=assigned ? "Material assigned to mesh slot 0. Ctrl+Z to undo." : "Selected mesh has no material slot 0.";
            }
            else status="Select a StaticModel or CustomGeometry node first.";
        }
        ImGui::EndDisabled();
        Vector4 diffuse=material_->GetShaderParameter("MatDiffColor").GetVector4(); float color[]={diffuse.x_,diffuse.y_,diffuse.z_,diffuse.w_};
        if (ImGui::ColorEdit4("Diffuse",color)) { material_->SetShaderParameter("MatDiffColor",Vector4(color[0],color[1],color[2],color[3])); materialDirty_=true; }
        Vector4 spec=material_->GetShaderParameter("MatSpecColor").GetVector4(); float shine=spec.w_;
        if (ImGui::SliderFloat("Shininess",&shine,1,128)) { spec.w_=shine; material_->SetShaderParameter("MatSpecColor",spec); materialDirty_=true; }
        const char* techniques[]={"No texture","Diffuse","Diffuse alpha mask"}; int selected=material_->GetTechnique(0) && material_->GetTechnique(0)->GetName()=="Techniques/Diff.xml" ? 1 : material_->GetTechnique(0) && material_->GetTechnique(0)->GetName()=="Techniques/DiffAlphaMask.xml" ? 2 : material_->GetTechnique(0) && material_->GetTechnique(0)->GetName()=="Techniques/NoTexture.xml" ? 0 : -1;
        if (ImGui::Combo("Technique",&selected,techniques,3)) { const char* names[]={"Techniques/NoTexture.xml","Techniques/Diff.xml","Techniques/DiffAlphaMask.xml"}; material_->SetTechnique(0,context_->GetSubsystem<ResourceCache>()->GetResource<Technique>(names[selected])); materialDirty_=true; }
        ImGui::SetNextItemWidth(-1); const bool textureEntered=ImGui::InputTextWithHint("##DiffuseTexture","Textures/Diffuse.png (Enter to apply)",textureName_,sizeof(textureName_),ImGuiInputTextFlags_EnterReturnsTrue);
        if (ImGui::Button("Apply texture") || textureEntered)
        {
            Texture2D* texture=nullptr;
            if (!textureName_[0] || (ValidResourceName(textureName_) && (texture=context_->GetSubsystem<ResourceCache>()->GetResource<Texture2D>(textureName_))))
            { material_->SetTexture(TU_DIFFUSE,texture); materialDirty_=true; status="Texture staged. Select a diffuse technique to display it."; }
            else status="Texture path is invalid or cannot be loaded; material unchanged.";
        }
        ImGui::TextDisabled("Output material resource");
        ImGui::SetNextItemWidth(-1); ImGui::InputText("##MaterialOutput",materialOutput_,sizeof(materialOutput_));
        ImGui::TextDisabled("Edits are staged; scenes update only after Save.");
    }
    else if (selected_.EndsWith(".mdl.import.xml"))
    {
        if (ImGui::Button("Load import settings"))
        {
            std::string source,output,error;
            if (ReadImportSettings((root_+"/"+selected_).CString(),importSettings_,source,output,error))
            { std::snprintf(source_,sizeof(source_),"%s",source.c_str()); std::snprintf(modelOutput_,sizeof(modelOutput_),"%s",output.c_str()); importer_=true; status="Settings loaded. Choose a new output name; existing models are protected."; }
            else status=error.c_str();
        }
    }
    else if (!image_) ImGui::TextWrapped("Select a model (.mdl), material XML or texture for preview. Other XML files are not treated as materials.");
    if (split) ImGui::EndChild();
    ImGui::End();
}
}
