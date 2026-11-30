#include "PlaySession.h"
#include <Atomic/Engine/Application.h>
#include <Atomic/Engine/EngineDefs.h>
#include <Atomic/Core/ProcessUtils.h>
#include <Atomic/Core/CoreEvents.h>
#include <Atomic/Core/Attribute.h>
#include <Atomic/Input/InputEvents.h>
#include <Atomic/Input/Input.h>
#include <Atomic/Resource/XMLFile.h>
#include <Atomic/Graphics/Camera.h>
#include <Atomic/Graphics/Drawable.h>
#include <Atomic/Graphics/CustomGeometry.h>
#include <Atomic/Graphics/Graphics.h>
#include <Atomic/Graphics/Light.h>
#include <Atomic/Graphics/Material.h>
#include <Atomic/Graphics/Octree.h>
#include <Atomic/Graphics/OctreeQuery.h>
#include <Atomic/Graphics/RenderSurface.h>
#include <Atomic/Graphics/Renderer.h>
#include <Atomic/Graphics/Texture2D.h>
#include <Atomic/Graphics/Viewport.h>
#include <Atomic/Graphics/Zone.h>
#include <Atomic/IO/File.h>
#include <Atomic/IO/IOEvents.h>
#include <Atomic/IO/Log.h>
#include <Atomic/IO/FileSystem.h>
#include <Atomic/IO/VectorBuffer.h>
#include <Atomic/Resource/ResourceCache.h>
#include <Atomic/Scene/Scene.h>
#include <Atomic/UI/SystemUI/SystemUI.h>
#include <SDL/include/SDL_hints.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#include <unistd.h>

#include "SceneDocument.h"
#include "EditorTheme.h"
#include "GizmoTransform.h"
#include "AssetWorkspace.h"
#include "ProjectWorkspace.h"
#ifdef HELL_EDITOR_SELF_TESTS
#include "GizmoTests.h"
#include "AssetTests.h"
#include "ProjectTests.h"
#include "AuthoringTests.h"
#endif
#include <ImGuizmo.h>
#include <imgui_internal.h>

using namespace Atomic;
using Hell::SceneDocument;

static String CanonicalPath(const String& path)
{
    char* resolved = realpath(path.CString(), nullptr);
    if (!resolved)
        return String::EMPTY;
    String result(resolved);
    std::free(resolved);
    return result;
}

static bool IsWithin(const String& root, const String& path)
{
    return !root.Empty() && (root == path || path.StartsWith(AddTrailingSlash(root)));
}

class HellEditor : public Application
{
    ATOMIC_OBJECT(HellEditor, Application);
public:
    explicit HellEditor(Context* context) : Application(context) {}

    void Setup() override
    {
        SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
        for (const String& arg : GetArguments())
        {
            selfTest_ |= arg == "--self-test" || arg == "--gizmo-self-test" || arg == "--asset-self-test" || arg == "--project-self-test" || arg == "--authoring-self-test";
            authoringSelfTest_ |= arg == "--authoring-self-test";
            projectSelfTest_ |= arg == "--project-self-test";
            assetSelfTest_ |= arg == "--asset-self-test";
            gizmoSelfTest_ |= arg == "--gizmo-self-test";
            smokeTest_ |= arg == "--smoke-test";
        }
        const String preferences = GetSubsystem<FileSystem>()->GetAppPreferencesDir("HellEngine", "Editor");
        engineParameters_[EP_HEADLESS] = selfTest_;
        engineParameters_[EP_SOUND] = false;
        engineParameters_[EP_FULL_SCREEN] = false;
        engineParameters_[EP_WINDOW_TITLE] = "Hell Engine | Native Editor";
        engineParameters_[EP_WINDOW_WIDTH] = 1440;
        engineParameters_[EP_WINDOW_HEIGHT] = 900;
        engineParameters_[EP_WINDOW_RESIZABLE] = true;
        engineParameters_[EP_LOG_NAME] = preferences + "HellEditor.log";
        engineParameters_[EP_RESOURCE_PREFIX_PATHS] = "";
        engineParameters_[EP_RESOURCE_PATHS] = GetSubsystem<FileSystem>()->GetProgramDir() + "Resources/CoreData;" + GetSubsystem<FileSystem>()->GetProgramDir() + "Resources/Editor";
        iniPath_ = preferences + "workspace-v091.ini";
        sessionPath_ = preferences + "session-v09.xml";
    }

    void Start() override
    {
        document_.reset(new SceneDocument(context_));
        if (selfTest_)
        {
#ifdef HELL_EDITOR_SELF_TESTS
            if (authoringSelfTest_) { exitCode_=RunAuthoringChecks(context_); engine_->Exit(); }
            else if (projectSelfTest_) { exitCode_=RunProjectChecks(context_); engine_->Exit(); }
            else if (assetSelfTest_) RunAssetTests();
            else if (gizmoSelfTest_) RunGizmoTests();
            else RunTests();
#else
            std::fputs("Self-tests are disabled. Configure with ATOMIC_BUILD_TESTS=ON to run them.\n",stderr);
            exitCode_=1;
            engine_->Exit();
#endif
            return;
        }
        engine_->SetMaxFps(60);
        static String stableIniPath;
        stableIniPath = iniPath_;
        ImGui::GetIO().IniFilename = stableIniPath.CString();
        ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
        Hell::ApplyEditorTheme(context_);
        assets_.reset(new Hell::AssetWorkspace(context_));
        cameraNode_ = new Node(context_);
        camera_ = cameraNode_->CreateComponent<Camera>();
        camera_->SetFarClip(300.0f);
        ResetCamera();
        viewport_ = new Viewport(context_, document_->GetScene(), camera_);
        texture_ = new Texture2D(context_);
        ResizeViewport(800, 600);
        SubscribeToEvent(E_SYSTEMUIFRAME, ATOMIC_HANDLER(HellEditor, Draw));
        SubscribeToEvent(E_BEGINFRAME, ATOMIC_HANDLER(HellEditor, FrameStart));
        status_ = "Ready";
        SubscribeToEvent(E_LOGMESSAGE,ATOMIC_HANDLER(HellEditor,HandleLog));
        if (session_.Load(context_,sessionPath_))
        {
            const String lastProject=session_.project, lastScene=session_.scene;
            if (!lastProject.Empty())
            {
                Hell::ProjectInfo info; String error;
                if (Hell::ReadProject(context_,lastProject,info,error)) SwitchProject(info);
                else status_="Last project was not reopened: "+error;
            }
            if (lastProject.Empty() && !session_.resources.Empty())
            {
                std::snprintf(projectPath_,sizeof(projectPath_),"%s",session_.resources.CString()); MountResources();
            }
            if (!lastScene.Empty() && (lastProject.Empty() || project_.file==lastProject))
                OpenScene(lastScene);
        }
        engine_->SetAutoExit(false);
        SubscribeToEvent(E_EXITREQUESTED, ATOMIC_HANDLER(HellEditor, RequestExit));
    }

    void Stop() override
    {
        if (texture_ && texture_->GetRenderSurface())
            texture_->GetRenderSurface()->SetViewport(0, nullptr);
        assets_.reset();
        viewport_.Reset();
        document_.reset();
    }

private:
    enum class PendingAction { None, NewScene, Quit, OpenScene, OpenProject };

    void ResetCamera()
    {
        camera_->SetOrthographic(false); camera_->SetFillMode(FILL_SOLID); viewMode_=0;
        cameraNode_->SetPosition(Vector3(7, 5, -9));
        cameraNode_->LookAt(Vector3::ZERO);
        yaw_ = cameraNode_->GetRotation().YawAngle();
        pitch_ = cameraNode_->GetRotation().PitchAngle();
    }

    void ResizeViewport(int width, int height)
    {
        if (width == width_ && height == height_)
            return;
        width_ = width;
        height_ = height;
        texture_->SetNumLevels(1);
        if (!texture_->SetSize(width, height, Graphics::GetRGBFormat(), TEXTURE_RENDERTARGET))
        {
            ErrorExit("Unable to allocate scene viewport.");
            return;
        }
        texture_->SetFilterMode(FILTER_BILINEAR);
        texture_->GetRenderSurface()->SetViewport(0, viewport_);
        texture_->GetRenderSurface()->SetUpdateMode(SURFACE_UPDATEALWAYS);
    }

    void RequestExit(StringHash, VariantMap&) { RequestAction(PendingAction::Quit); }

    void FrameStart(StringHash, VariantMap&)
    {
        if (play_.Update()) status_ = play_.Status().c_str();
        if (quit_)
            engine_->Exit();
    }

    void StartPlay()
    {
        if (play_.IsRunning()) return;
        document_->FinishEdit();
        FileSystem* fs = GetSubsystem<FileSystem>();
        const String executable = fs->GetProgramDir() + "HellPlayer";
        if (!fs->FileExists(executable))
        {
            status_ = "HellPlayer is missing. Rebuild the HellEditor target.";
            return;
        }
        const std::string snapshot = document_->Snapshot();
        play_.Start(executable.CString(), fs->GetAppPreferencesDir("HellEngine", "Editor").CString(),
            snapshot, resourceRoot_.CString(), cameraNode_->GetWorldPosition().ToString().CString(),
            cameraNode_->GetWorldRotation().ToString().CString());
        status_ = play_.Status().c_str();
    }

    void RequestAction(PendingAction action)
    {
        document_->FinishEdit();
        if (document_->IsDirty() || (assets_ && assets_->IsDirty()))
            action_ = action;
        else
            ApplyAction(action);
    }

    void ApplyAction(PendingAction action)
    {
        if (action == PendingAction::NewScene)
        {
            document_->New(); path_[0]=0; RememberSession();
        }
        else if (action == PendingAction::Quit)
            quit_ = true;
        else if (action == PendingAction::OpenScene)
        {
            OpenScene(pendingScene_);
            pendingScene_.Clear();
        }
        else if (action == PendingAction::OpenProject)
            SwitchProject(pendingProject_);
        viewport_->SetScene(document_->GetScene());
    }

    void RememberSession()
    {
        session_.Remember(project_.file,path_); session_.resources=resourceRoot_;
        if (!session_.Save(context_,sessionPath_)) status_ += " Session could not be saved.";
    }

    bool OpenScene(const String& file)
    {
        const String resolved=CanonicalPath(file);
        if (resolved.Empty() || GetExtension(resolved)!=".xml" || resolved.Length()>=sizeof(path_))
        { status_="Choose an existing scene XML file."; return false; }
        if (!resourceRoot_.Empty() && !IsWithin(resourceRoot_,resolved))
        { status_="Scene must be inside the current project resource directory."; return false; }
        if (!document_->Load(resolved)) { status_=document_->Error(); return false; }
        std::snprintf(path_,sizeof(path_),"%s",resolved.CString());
        viewport_->SetScene(document_->GetScene()); status_="Scene opened."; RememberSession(); return true;
    }

    bool SaveScene(bool saveAs=false)
    {
        if (saveAs || !path_[0])
        {
            sceneDialog_=2; replaceScene_=false;
            std::snprintf(sceneInput_,sizeof(sceneInput_),"%s",path_[0] ? path_ :
                (resourceRoot_.Empty() ? (GetSubsystem<FileSystem>()->GetAppPreferencesDir("HellEngine","Editor")+"Scene.xml").CString() : (resourceRoot_+"/Scene.xml").CString()));
            return false;
        }
        if (!document_->Save(path_)) { status_=document_->Error(); return false; }
        status_="Scene saved."; RememberSession(); return true;
    }

    bool SwitchProject(const Hell::ProjectInfo& info)
    {
        if (play_.IsRunning()) { status_="Stop the player before changing projects."; return false; }
        auto* cache=GetSubsystem<ResourceCache>();
        if (cache->GetNumBackgroundLoadResources()) { status_="Wait for background resource loading to finish before switching projects."; return false; }
        const String oldRoot=resourceRoot_;
        auto previousResources=Hell::DetachProjectResources(context_,oldRoot);
        auto previousDocument=std::move(document_);
        auto previousAssets=std::move(assets_);
        viewport_->SetScene(nullptr);
        if (!oldRoot.Empty()) cache->RemoveResourceDir(oldRoot);
        bool mounted=cache->AddResourceDir(info.resources);
        document_.reset(new SceneDocument(context_));
        const bool loaded=mounted && (info.scene.Empty() || document_->Load(info.scene));
        if (!loaded)
        {
            const String failure=mounted ? document_->Error() : "Resource directory could not be mounted.";
            document_.reset(); Hell::DetachProjectResources(context_,info.resources); cache->RemoveResourceDir(info.resources);
            if (!oldRoot.Empty()) cache->AddResourceDir(oldRoot);
            for (const auto& resource:previousResources) cache->AddManualResource(resource);
            document_=std::move(previousDocument);
            status_="Previous scene restored. "+failure;
        }
        else
        {
            resourceRoot_=info.resources; project_=info;
            std::snprintf(path_,sizeof(path_),"%s",info.scene.CString());
            status_="Project opened: "+info.name;
        }
        if (loaded) assets_.reset(new Hell::AssetWorkspace(context_));
        else assets_=std::move(previousAssets);
        assets_->SetRoot(resourceRoot_);
        assetFolder_=resourceRoot_; selectedAsset_.Clear(); RefreshAssets();
        viewport_->SetScene(document_->GetScene());
        if (loaded) RememberSession(); return loaded;
    }

    void WorkspaceDialogs()
    {
        if (sceneDialog_) ImGui::OpenPopup("Scene file");
        ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x*.5f,ImGui::GetIO().DisplaySize.y*.5f),ImGuiCond_Always,ImVec2(.5f,.5f));
        ImGui::SetNextWindowSize(ImVec2(620,240));
        if (ImGui::BeginPopupModal("Scene file",nullptr,ImGuiWindowFlags_NoResize))
        {
            ImGui::TextUnformatted(sceneDialog_==1 ? "Open scene XML (absolute path)" : "Save scene as (absolute XML path)");
            ImGui::SetNextItemWidth(560); if (ImGui::InputText("##ScenePath",sceneInput_,sizeof(sceneInput_))) replaceScene_=false;
            if (ImGui::Button(sceneDialog_==1 ? "Open" : "Save"))
            {
                if (sceneDialog_==1) { pendingScene_=sceneInput_; sceneDialog_=0; ImGui::CloseCurrentPopup(); RequestAction(PendingAction::OpenScene); }
                else
                {
                    const String candidate=sceneInput_,parent=CanonicalPath(GetPath(candidate));
                    if (!candidate.StartsWith("/") || GetExtension(candidate)!=".xml" || parent.Empty() ||
                        (!resourceRoot_.Empty() && !IsWithin(resourceRoot_,parent)))
                        status_="Choose an absolute XML path inside the current resource directory.";
                    else if (GetSubsystem<FileSystem>()->Exists(candidate)) replaceScene_=true;
                    else if (document_->Save(candidate))
                    {
                        std::snprintf(path_,sizeof(path_),"%s",candidate.CString()); status_="Scene saved."; RememberSession();
                        sceneDialog_=0; ImGui::CloseCurrentPopup();
                    }
                    else status_=document_->Error();
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) { sceneDialog_=0; resumeAction_=PendingAction::None; replaceScene_=false; ImGui::CloseCurrentPopup(); }
            ImGui::TextWrapped("%s",status_.CString());
            if (replaceScene_)
            {
                ImGui::TextUnformatted("File exists. Replace this scene?");
                if (ImGui::Button("Confirm replace"))
                {
                    if (document_->Save(sceneInput_))
                    { std::snprintf(path_,sizeof(path_),"%s",sceneInput_); status_="Scene saved."; RememberSession(); sceneDialog_=0; ImGui::CloseCurrentPopup(); }
                    else status_=document_->Error();
                    replaceScene_=false;
                }
                ImGui::SameLine(); if (ImGui::Button("Keep existing")) replaceScene_=false;
            }
            ImGui::EndPopup();
        }
        if (projectDialog_) ImGui::OpenPopup("Project workspace");
        ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x*.5f,ImGui::GetIO().DisplaySize.y*.5f),ImGuiCond_Always,ImVec2(.5f,.5f));
        ImGui::SetNextWindowSize(ImVec2(620,260));
        if (ImGui::BeginPopupModal("Project workspace",nullptr,ImGuiWindowFlags_NoResize))
        {
            ImGui::TextUnformatted(projectDialog_==1 ? "Open Project.hell.xml (absolute path)" : "Create project in an existing empty directory");
            ImGui::SetNextItemWidth(560); ImGui::InputText("##ProjectFile",projectInput_,sizeof(projectInput_));
            if (projectDialog_==2) ImGui::InputText("Name",projectName_,sizeof(projectName_));
            if (ImGui::Button(projectDialog_==1 ? "Open project" : "Create project"))
            {
                const bool ok=projectDialog_==1 ? Hell::ReadProject(context_,projectInput_,pendingProject_,status_) :
                    Hell::CreateProject(context_,projectInput_,projectName_,pendingProject_,status_);
                if (ok) { projectDialog_=0; ImGui::CloseCurrentPopup(); RequestAction(PendingAction::OpenProject); }
            }
            ImGui::SameLine(); if (ImGui::Button("Cancel")) { projectDialog_=0; ImGui::CloseCurrentPopup(); }
            ImGui::TextWrapped("%s",status_.CString()); ImGui::EndPopup();
        }
        if (resumeAction_ != PendingAction::None && !sceneDialog_)
        {
            const auto next=resumeAction_; resumeAction_=PendingAction::None;
            if (!document_->IsDirty()) RequestAction(next);
        }
    }

    void HandleLog(StringHash,VariantMap& data)
    {
        const String message=data[LogMessage::P_MESSAGE].GetString();
        if (message.Trimmed().EndsWith("Saving scene to")) return;
        console_.push_back({message.Substring(0,4096),data[LogMessage::P_LEVEL].GetInt()});
        if (console_.size()>500) console_.erase(console_.begin());
    }

    void DrawConsole()
    {
        if (!ImGui::Begin("Console")) { ImGui::End(); return; }
        if (ImGui::Button("Clear")) console_.clear();
        ImGui::SameLine(); ImGui::SetNextItemWidth(105);
        const char* levels[]={"All","Warnings","Errors"}; ImGui::Combo("##Level",&logLevel_,levels,3);
        ImGui::SameLine(); ImGui::Checkbox("Follow",&logFollow_);
        ImGui::SameLine(); ImGui::SetNextItemWidth(-1); ImGui::InputTextWithHint("##LogFilter","Search output",logSearch_,sizeof(logSearch_));
        ImGui::BeginChild("Log lines",ImVec2(0,0),false,ImGuiWindowFlags_HorizontalScrollbar);
        const bool atEnd=ImGui::GetScrollY()>=ImGui::GetScrollMaxY()-4;
        for (unsigned index=0;index<console_.size();++index)
        {
            const auto& line=console_[index];
            if ((logLevel_==1 && line.level<LOG_WARNING) || (logLevel_==2 && line.level<LOG_ERROR) || (logSearch_[0] && !line.text.Contains(logSearch_,false))) continue;
            const ImVec4 color=line.level>=LOG_ERROR ? ImVec4(1,.4f,.4f,1) : line.level==LOG_WARNING ? ImVec4(1,.75f,.3f,1) : ImGui::GetStyleColorVec4(ImGuiCol_Text);
            ImGui::PushStyleColor(ImGuiCol_Text,color); ImGui::TextUnformatted(line.text.CString()); ImGui::PopStyleColor();
            ImGui::PushID(static_cast<int>(index));
            if (ImGui::BeginPopupContextItem("Log entry")) { if (ImGui::MenuItem("Copy")) ImGui::SetClipboardText(line.text.CString()); ImGui::EndPopup(); }
            ImGui::PopID();
        }
        if (logFollow_ && atEnd) ImGui::SetScrollHereY(1);
        ImGui::EndChild(); ImGui::End();
    }

    void CreateMenu()
    {
        if (ImGui::MenuItem("Empty object")) { document_->AddNode(false); focusDetails_=true; }
        if (ImGui::MenuItem("Cube")) { document_->AddNode(true); focusDetails_=true; }
        const char* types[]={"Light","Camera","StaticModel","ParticleEmitter","RigidBody","PhysicsWorld","Zone"};
        for (const char* type:types) if (ImGui::MenuItem(type))
        {
            if (!document_->AddNode(false,type)) status_=document_->Error(); else focusDetails_=true;
        }
    }

    void NodeDropTarget(Node* parent)
    {
        if (ImGui::BeginDragDropTarget())
        {
            if (const ImGuiPayload* payload=ImGui::AcceptDragDropPayload("HELL_NODE"))
                if (payload->DataSize==sizeof(unsigned)) { reparentNode_=*static_cast<const unsigned*>(payload->Data); reparentTarget_=parent->GetID(); }
            ImGui::EndDragDropTarget();
        }
    }

    void ViewOptions()
    {
        ImGui::SetNextItemWidth(105); const char* modes[]={"Lit","Wireframe","Points"};
        if (ImGui::Combo("##ViewMode",&viewMode_,modes,3)) camera_->SetFillMode(static_cast<FillMode>(viewMode_));
        ImGui::SameLine(); bool ortho=camera_->IsOrthographic();
        if (ImGui::Checkbox("Ortho",&ortho)) { camera_->SetOrthographic(ortho); camera_->SetOrthoSize(15); }
        ImGui::SameLine(); if (ImGui::Button("View")) ImGui::OpenPopup("Viewport settings");
        if (ImGui::BeginPopup("Viewport settings"))
        {
            if (ImGui::MenuItem("Focus selection","F")) FocusSelection();
            if (ImGui::MenuItem("Reset camera")) ResetCamera();
            bool shadows=GetSubsystem<Renderer>()->GetDrawShadows();
            if (ImGui::Checkbox("Preview shadows",&shadows)) GetSubsystem<Renderer>()->SetDrawShadows(shadows);
            ImGui::Checkbox("Frame statistics",&showStats_);
            ImGui::Separator(); ImGui::TextDisabled("Q/W/E/R: tools   X: space");
            ImGui::TextDisabled("Right mouse + WASD/QE: fly"); ImGui::TextDisabled("F: focus   Escape: cancel transform");
            ImGui::EndPopup();
        }
        if (showStats_)
        {
            ImGui::SameLine(); auto* graphics=GetSubsystem<Graphics>();
            ImGui::TextDisabled("%.1f ms | %u batches | %u primitives",ImGui::GetIO().DeltaTime*1000,graphics->GetNumBatches(),graphics->GetNumPrimitives());
        }
    }

    bool MatchesHierarchy(Node* node) const
    {
        if (!hierarchyFilter_[0] || node->GetName().Contains(hierarchyFilter_, false)) return true;
        for (const SharedPtr<Node>& child : node->GetChildren())
            if (MatchesHierarchy(child)) return true;
        return false;
    }

    void DrawTree(Node* node)
    {
        if (!MatchesHierarchy(node)) return;
        if (hierarchyFilter_[0]) ImGui::SetNextItemOpen(true);
        ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_DefaultOpen;
        if (document_->GetSelection() == node)
            flags |= ImGuiTreeNodeFlags_Selected;
        if (!node->GetNumChildren())
            flags |= ImGuiTreeNodeFlags_Leaf;
        const bool open = ImGui::TreeNodeEx(static_cast<void*>(node), flags, "%s", node->GetName().Empty() ? "Unnamed node" : node->GetName().CString());
        if (ImGui::IsItemClicked())
        { document_->Select(node->GetID()); focusDetails_=true; }
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) { document_->Select(node->GetID()); FocusSelection(); }
        if (ImGui::BeginDragDropSource())
        { const unsigned id=node->GetID(); ImGui::SetDragDropPayload("HELL_NODE",&id,sizeof(id)); ImGui::TextUnformatted(node->GetName().CString()); ImGui::EndDragDropSource(); }
        NodeDropTarget(node);
        if (ImGui::BeginPopupContextItem())
        {
            if (ImGui::MenuItem("Focus", "F")) { treeNode_=node->GetID(); treeAction_=3; }
            if (ImGui::MenuItem("Duplicate", "Ctrl+D")) { treeNode_=node->GetID(); treeAction_=1; }
            if (ImGui::MenuItem("Delete", "Delete")) { treeNode_=node->GetID(); treeAction_=2; }
            ImGui::EndPopup();
        }
        if (open)
        {
            for (const SharedPtr<Node>& child : node->GetChildren())
                DrawTree(child);
            ImGui::TreePop();
        }
    }

    bool ResourceField(const char* label, ResourceRef& ref)
    {
        char name[1024];
        std::snprintf(name, sizeof(name), "%s", ref.name_.CString());
        if (label[0] != '#') ImGui::TextUnformatted(label);
        ImGui::SetNextItemWidth(-1);
        bool apply = ImGui::InputText("##Resource", name, sizeof(name), ImGuiInputTextFlags_EnterReturnsTrue);
        if (ImGui::BeginDragDropTarget())
        {
            if (const ImGuiPayload* payload=ImGui::AcceptDragDropPayload("HELL_RESOURCE"))
            { std::snprintf(name,sizeof(name),"%s",static_cast<const char*>(payload->Data)); apply=true; }
            ImGui::EndDragDropTarget();
        }
        if (!resourceRoot_.Empty() && !selectedAsset_.Empty())
        {
            if (ImGui::SmallButton("Use selected"))
            {
                const String file = CanonicalPath(AddTrailingSlash(assetFolder_) + selectedAsset_);
                if (IsWithin(resourceRoot_, file))
                {
                    const String relative = file.Substring(AddTrailingSlash(resourceRoot_).Length());
                    std::snprintf(name, sizeof(name), "%s", relative.CString());
                    apply = true;
                }
            }
        }
        if (!apply)
            return false;
        if (name[0] && !GetSubsystem<ResourceCache>()->GetResource(ref.type_, name))
        {
            status_ = "Resource could not be loaded as the required type; attribute unchanged.";
            return false;
        }
        ref.name_ = name;
        return true;
    }

    void ComponentAttributes(Component* component)
    {
        const Vector<AttributeInfo>* attributes = component->GetAttributes();
        if (!attributes)
            return;
        if (!ImGui::BeginTable("Properties",2,ImGuiTableFlags_SizingStretchProp)) return;
        ImGui::TableSetupColumn("Property",ImGuiTableColumnFlags_WidthStretch,.43f);
        ImGui::TableSetupColumn("Value",ImGuiTableColumnFlags_WidthStretch,.57f);
        for (unsigned i = 0; i < attributes->Size(); ++i)
        {
            const AttributeInfo& attr = attributes->At(i);
            if (!(attr.mode_ & AM_FILE) || (attr.mode_ & AM_NOEDIT) ||
                (attr.mode_ & AM_FILEREADONLY) == AM_FILEREADONLY ||
                (attr.mode_ & (AM_NODEID | AM_COMPONENTID | AM_NODEIDVECTOR)))
                continue;
            if (attributeFilter_[0] && !attr.name_.Contains(attributeFilter_, false))
                continue;
            ImGui::TableNextRow(); ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            ImGui::TextWrapped("%s",attr.name_.CString());
            ImGui::TableSetColumnIndex(1);
            ImGui::PushID(static_cast<int>(i));
            Variant value = component->GetAttribute(i);
            bool changed = false;
            ImGui::SetNextItemWidth(-1);
            const char* label = "##value";
            switch (value.GetType())
            {
            case VAR_BOOL:
            {
                bool v = value.GetBool();
                changed = ImGui::Checkbox(label, &v);
                value = v;
                break;
            }
            case VAR_INT:
            {
                int v = value.GetInt();
                if (attr.enumNames_)
                {
                    int count = 0;
                    while (attr.enumNames_[count] && attr.enumNames_[count][0]) ++count;
                    changed = ImGui::Combo(label, &v, attr.enumNames_, count);
                }
                else
                    changed = ImGui::InputInt(label, &v);
                value = v;
                break;
            }
            case VAR_FLOAT:
            {
                float v = value.GetFloat();
                changed = ImGui::DragFloat(label, &v, 0.02f);
                value = v;
                break;
            }
            case VAR_DOUBLE:
            {
                double v=value.GetDouble(); changed=ImGui::InputDouble(label,&v,0,0,"%.6g"); value=v; break;
            }
            case VAR_INT64:
            {
                long long v=value.GetInt64(); changed=ImGui::InputScalar(label,ImGuiDataType_S64,&v); value=v; break;
            }
            case VAR_VECTOR4:
            {
                Vector4 v=value.GetVector4(); float a[]={v.x_,v.y_,v.z_,v.w_};
                changed=ImGui::DragFloat4(label,a,.05f); value=Vector4(a[0],a[1],a[2],a[3]); break;
            }
            case VAR_INTVECTOR2:
            {
                IntVector2 v=value.GetIntVector2(); int a[]={v.x_,v.y_};
                changed=ImGui::InputInt2(label,a); value=IntVector2(a[0],a[1]); break;
            }
            case VAR_INTVECTOR3:
            {
                IntVector3 v=value.GetIntVector3(); int a[]={v.x_,v.y_,v.z_};
                changed=ImGui::InputInt3(label,a); value=IntVector3(a[0],a[1],a[2]); break;
            }
            case VAR_INTRECT:
            {
                IntRect v=value.GetIntRect(); int a[]={v.left_,v.top_,v.right_,v.bottom_};
                changed=ImGui::InputInt4(label,a); value=IntRect(a[0],a[1],a[2],a[3]); break;
            }
            case VAR_RECT:
            {
                Rect v=value.GetRect(); float a[]={v.min_.x_,v.min_.y_,v.max_.x_,v.max_.y_};
                changed=ImGui::DragFloat4(label,a,.05f); value=Rect(a[0],a[1],a[2],a[3]); break;
            }
            case VAR_VECTOR2:
            {
                Vector2 v = value.GetVector2();
                float a[] = {v.x_, v.y_};
                changed = ImGui::DragFloat2(label, a, 0.05f);
                value = Vector2(a[0], a[1]);
                break;
            }
            case VAR_VECTOR3:
            {
                Vector3 v = value.GetVector3();
                float a[] = {v.x_, v.y_, v.z_};
                changed = ImGui::DragFloat3(label, a, 0.05f);
                value = Vector3(a[0], a[1], a[2]);
                break;
            }
            case VAR_QUATERNION:
            {
                Vector3 v = value.GetQuaternion().EulerAngles();
                float a[] = {v.x_, v.y_, v.z_};
                changed = ImGui::DragFloat3(label, a, 0.5f);
                value = Quaternion(a[0], a[1], a[2]);
                break;
            }
            case VAR_COLOR:
            {
                Color v = value.GetColor();
                float a[] = {v.r_, v.g_, v.b_, v.a_};
                changed = ImGui::ColorEdit4(label, a);
                value = Color(a[0], a[1], a[2], a[3]);
                break;
            }
            case VAR_STRING:
            {
                const String& v = value.GetString();
                if (v.Length() >= 1024)
                {
                    ImGui::TextDisabled("Long text (read only)");
                    break;
                }
                char text[1024];
                std::snprintf(text, sizeof(text), "%s", v.CString());
                changed = ImGui::InputText(label, text, sizeof(text));
                value = String(text);
                break;
            }
            case VAR_RESOURCEREF:
            {
                ResourceRef ref = value.GetResourceRef();
                changed = ResourceField(label, ref);
                value = ref;
                break;
            }
            case VAR_RESOURCEREFLIST:
            {
                ResourceRefList refs = value.GetResourceRefList();
                ImGui::TextDisabled("%u slots", refs.names_.Size());
                for (unsigned slot = 0; slot < refs.names_.Size(); ++slot)
                {
                    ImGui::PushID(static_cast<int>(slot));
                    ResourceRef ref(refs.type_, refs.names_[slot]);
                    if (ResourceField("Slot", ref))
                    {
                        refs.names_[slot] = ref.name_;
                        changed = true;
                    }
                    ImGui::PopID();
                }
                value = refs;
                break;
            }
            default:
                ImGui::TextDisabled("%s",value.ToString().Substring(0,100).CString());
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("Structured attribute: read only in this editor");
                break;
            }
            if (changed)
            {
                document_->BeginEdit();
                component->SetAttribute(i, value);
                component->ApplyAttributes();
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    bool AxisFields(const char* id,float* values,float speed,float reset,float minimum=0,float maximum=0)
    {
        bool changed=false; ImGui::PushID(id);
        if (ImGui::BeginTable("Axes",3,ImGuiTableFlags_SizingStretchSame))
        {
            const char* names[]={"X","Y","Z"}; const ImVec4 colors[]={ImVec4(.95f,.38f,.38f,1),ImVec4(.45f,.82f,.4f,1),ImVec4(.35f,.65f,1,1)};
            for (int axis=0;axis<3;++axis)
            {
                ImGui::TableNextColumn(); ImGui::PushID(axis); ImGui::PushStyleColor(ImGuiCol_Text,colors[axis]);
                if (ImGui::Button(names[axis],ImVec2(18,0))) { values[axis]=reset; changed=true; }
                ImGui::PopStyleColor(); if (ImGui::IsItemHovered()) ImGui::SetTooltip("Reset %s",names[axis]);
                ImGui::SameLine(0,2); ImGui::SetNextItemWidth(-1);
                changed|=ImGui::DragFloat("##Axis",&values[axis],speed,minimum,maximum,"%.3f");
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        ImGui::PopID(); return changed;
    }

    void Inspector()
    {
        Node* node = document_->GetSelection();
        if (!node)
        {
            ImGui::TextDisabled("Select a node in the hierarchy or viewport.");
            return;
        }
        char name[256];
        std::snprintf(name, sizeof(name), "%s", node->GetName().CString());

        bool enabled = node->IsEnabled();
        if (ImGui::Checkbox("##Enabled",&enabled)) { document_->BeginEdit(); node->SetEnabled(enabled); }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Enabled in scene and player");
        ImGui::SameLine(); ImGui::SetNextItemWidth(-1);
        if (ImGui::InputText("##NodeName", name, sizeof(name)))
        {
            document_->BeginEdit();
            node->SetName(name);
        }
        ImGui::Separator();
        ImGui::TextUnformatted("Transform");
        if (ImGui::BeginPopupContextItem("Transform actions"))
        {
            if (ImGui::MenuItem("Reset transform")) { document_->FinishEdit(); document_->BeginEdit(); node->SetTransform(Vector3::ZERO,Quaternion::IDENTITY,Vector3::ONE); document_->FinishEdit(); }
            ImGui::EndPopup();
        }
        Vector3 position = node->GetPosition();
        Vector3 rotation = node->GetRotation().EulerAngles();
        Vector3 scale = node->GetScale();
        float p[] = {position.x_, position.y_, position.z_};
        float r[] = {rotation.x_, rotation.y_, rotation.z_};
        float s[] = {scale.x_, scale.y_, scale.z_};
        ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Position"); ImGui::SameLine(75);
        ImGui::SetNextItemWidth(-1);
        if (AxisFields("Position",p,.05f,0))
        {
            document_->BeginEdit();
            node->SetPosition(Vector3(p[0],p[1],p[2]));
        }
        ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Rotation"); ImGui::SameLine(75);
        ImGui::SetNextItemWidth(-1);
        if (AxisFields("Rotation",r,.5f,0))
        {
            document_->BeginEdit();
            node->SetRotation(Quaternion(r[0],r[1],r[2]));
        }
        ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Scale"); ImGui::SameLine(75);
        ImGui::SetNextItemWidth(-1);
        if (AxisFields("Scale",s,.02f,1,.01f,1000))
        {
            document_->BeginEdit();
            node->SetScale(Vector3(s[0],s[1],s[2]));
        }
        ImGui::Separator();

        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##AttributeFilter", "Filter component properties...", attributeFilter_, sizeof(attributeFilter_));
        std::vector<String> types;
        for (const auto& factory:context_->GetObjectFactories())
            if (factory.second_->GetTypeInfo()->IsTypeOf(Component::GetTypeStatic())) types.push_back(factory.second_->GetFactoryTypeName());
        std::sort(types.begin(),types.end());
        if (ImGui::Button("+ Add Component",ImVec2(-1,0))) ImGui::OpenPopup("Add Component");
        if (ImGui::BeginPopup("Add Component"))
        {
            ImGui::SetNextItemWidth(240); ImGui::InputTextWithHint("##ComponentSearch","Search components",componentSearch_,sizeof(componentSearch_));
            ImGui::BeginChild("Component types",ImVec2(260,240));
            for (const auto& type:types)
                if ((!componentSearch_[0] || type.Contains(componentSearch_,false)) && ImGui::Selectable(type.CString()))
                { if (!document_->AddComponent(type)) status_="Component already exists or is unavailable"; ImGui::CloseCurrentPopup(); }
            ImGui::EndChild(); ImGui::EndPopup();
        }

        Component* remove = nullptr;
        for (const SharedPtr<Component>& component : node->GetComponents())
        {
            ImGui::PushID(component.Get());
            if (ImGui::CollapsingHeader(component->GetTypeName().CString(), ImGuiTreeNodeFlags_DefaultOpen))
            {
                ComponentAttributes(component);
                if (component->GetTypeName() != "Octree" && ImGui::SmallButton("Remove component"))
                    remove = component;
            }
            ImGui::PopID();
        }
        if (remove)
            document_->RemoveComponent(remove);

    }

    void FocusSelection()
    {
        Node* node = document_->GetSelection();
        if (!node)
            return;
        Vector3 center = node->GetWorldPosition();
        float distance = 5.0f;
        if (Drawable* drawable = node->GetDerivedComponent<Drawable>())
        {
            const BoundingBox& bounds = drawable->GetWorldBoundingBox();
            center = bounds.Center();
            distance = std::max(2.0f, bounds.Size().Length() * 1.5f);
        }
        cameraNode_->SetPosition(center - cameraNode_->GetWorldDirection() * distance);
        if (camera_->IsOrthographic()) camera_->SetOrthoSize(std::max(1.0f,distance*1.5f));
    }

    void SelectionOverlay(const ImVec2& origin, int width, int height)
    {
        Node* node = document_->GetSelection();
        if (!node || node == document_->GetScene())
            return;
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->PushClipRect(origin, ImVec2(origin.x + width, origin.y + height), true);
        const auto line = [&](const Vector3& a, const Vector3& b, ImU32 color) {
            const Vector3 eye = cameraNode_->GetWorldPosition();
            const Vector3 forward = cameraNode_->GetWorldDirection();
            if ((a - eye).DotProduct(forward) <= camera_->GetNearClip() ||
                (b - eye).DotProduct(forward) <= camera_->GetNearClip())
                return;
            const Vector2 p = camera_->WorldToScreenPoint(a);
            const Vector2 q = camera_->WorldToScreenPoint(b);
            draw->AddLine(ImVec2(origin.x + p.x_ * width, origin.y + p.y_ * height),
                ImVec2(origin.x + q.x_ * width, origin.y + q.y_ * height), color, 2.0f);
        };
        if (Drawable* drawable = node->GetDerivedComponent<Drawable>())
        {
            const BoundingBox& bounds = drawable->GetWorldBoundingBox();
            Vector3 points[8];
            for (unsigned i = 0; i < 8; ++i)
                points[i] = Vector3(i & 1 ? bounds.max_.x_ : bounds.min_.x_,
                    i & 2 ? bounds.max_.y_ : bounds.min_.y_, i & 4 ? bounds.max_.z_ : bounds.min_.z_);
            for (unsigned i = 0; i < 8; ++i)
                for (unsigned axis = 1; axis <= 4; axis <<= 1)
                    if (!(i & axis)) line(points[i], points[i | axis], IM_COL32(255, 190, 65, 255));
        }
        draw->PopClipRect();
    }

    void GizmoToolbar()
    {
        ImGui::BeginDisabled(gizmoEditing_);
        const char* tools[] = {"Select", "Move", "Rotate", "Scale"};
        for (int i = 0; i < 4; ++i)
        {
            if (i) ImGui::SameLine();
            if (ImGui::Selectable(tools[i], static_cast<int>(tool_) == i, 0, ImVec2(52, 0)))
                tool_ = static_cast<Hell::TransformTool>(i);
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(tool_ == Hell::TransformTool::Scale);
        if (ImGui::Button(tool_ == Hell::TransformTool::Scale ? "Local (scale)" : localGizmo_ ? "Local##space" : "World##space")) localGizmo_ = !localGizmo_;
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::Checkbox("Snap", &snapGizmo_);
        ImGui::SameLine();
        if (ImGui::Button("Settings")) ImGui::OpenPopup("Snap settings");
        if (ImGui::BeginPopup("Snap settings"))
        {
            ImGui::TextUnformatted("Snap increments");
            ImGui::InputFloat("Move (units)", &moveSnap_, 0.1f, 1.0f);
            ImGui::InputFloat("Rotate (degrees)", &rotateSnap_, 1.0f, 15.0f);
            ImGui::InputFloat("Scale (factor)", &scaleSnap_, 0.05f, 0.1f);
            moveSnap_ = std::isfinite(moveSnap_) ? Clamp(moveSnap_, 0.001f, 10000.0f) : 0.5f;
            rotateSnap_ = std::isfinite(rotateSnap_) ? Clamp(rotateSnap_, 0.1f, 180.0f) : 15.0f;
            scaleSnap_ = std::isfinite(scaleSnap_) ? Clamp(scaleSnap_, 0.001f, 10.0f) : 0.1f;
            ImGui::TextDisabled("Scale handles follow local axes in either space mode.");
            ImGui::EndPopup();
        }
        ImGui::EndDisabled();
    }

    bool DrawGizmo(const ImVec2& origin, int width, int height, bool hovered)
    {
        ImGuiIO& io = ImGui::GetIO();
        if (gizmoCancelled_)
        {
            if (!ImGui::IsMouseDown(0)) gizmoCancelled_ = false;
            return true;
        }
        if (gizmoEditing_ && (ImGui::IsKeyPressed(ImGuiKey_Escape, false) ||
            !GetSubsystem<Input>()->HasFocus() || action_ != PendingAction::None || quit_))
        {
            ImGuizmo::Enable(false);
            document_->CancelEdit();
            gizmoEditing_ = false;
            gizmoCancelled_ = true;
            status_ = "Transform cancelled.";
            return true;
        }
        Node* node = document_->GetSelection();
        if (!node || node == document_->GetScene() || tool_ == Hell::TransformTool::Select) return false;
        if (!Hell::CanManipulate(node))
        {
            ImGui::GetWindowDrawList()->AddText(origin, IM_COL32(255,190,65,255),
                "Gizmos need positive, non-zero node and ancestor scales. Use the inspector.");
            return false;
        }
        ImGuizmo::SetDrawlist(ImGui::GetWindowDrawList());
        ImGuizmo::SetRect(origin.x, origin.y, static_cast<float>(width), static_cast<float>(height));
        ImGuizmo::SetOrthographic(camera_->IsOrthographic());
        ImGuizmo::SetID(static_cast<int>(node->GetID()));
        ImGuizmo::Enable(gizmoEditing_ || (hovered && !ImGui::IsMouseDown(1) && !io.WantTextInput && !ImGui::IsAnyItemActive()));
        const Matrix4 view = Hell::ToGizmoMatrix(camera_->GetView().ToMatrix4());
        const Matrix4 projection = Hell::ToGizmoMatrix(camera_->GetProjection());
        Matrix4 model = Hell::ToGizmoMatrix(Hell::GizmoModel(node));
        const ImGuizmo::OPERATION operation = tool_ == Hell::TransformTool::Move ? ImGuizmo::TRANSLATE :
            tool_ == Hell::TransformTool::Rotate ? ImGuizmo::ROTATE : ImGuizmo::SCALE;
        const float amount = tool_ == Hell::TransformTool::Move ? moveSnap_ : tool_ == Hell::TransformTool::Rotate ? rotateSnap_ : scaleSnap_;
        const float snap[] = {amount, amount, amount};
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->PushClipRect(origin, ImVec2(origin.x + width, origin.y + height), true);
        const bool changed = ImGuizmo::Manipulate(view.Data(), projection.Data(), operation,
            (localGizmo_ || tool_ == Hell::TransformTool::Scale) ? ImGuizmo::LOCAL : ImGuizmo::WORLD, const_cast<float*>(model.Data()), nullptr,
            snapGizmo_ ? snap : nullptr);
        draw->PopClipRect();
        const bool usingGizmo = ImGuizmo::IsUsing();
        if (usingGizmo && !gizmoEditing_)
        {
            document_->FinishEdit();
            document_->BeginEdit();
            gizmoEditing_ = true;
            gizmoNode_ = node->GetID();
        }
        if (changed && gizmoEditing_ && node->GetID() == gizmoNode_)
            Hell::ApplyGizmoMatrix(node, Hell::GizmoMatrix(model.Data()), tool_);
        if (!usingGizmo && gizmoEditing_)
        {
            document_->FinishEdit();
            gizmoEditing_ = false;
            status_ = "Transform applied. Ctrl+Z to undo.";
        }
        return usingGizmo || (hovered && !ImGui::IsMouseDown(1) && !io.WantTextInput && ImGuizmo::IsOver());
    }

    void SceneView()
    {
        GizmoToolbar();
        if (ImGui::GetContentRegionAvail().x>800) ImGui::SameLine();
        ViewOptions();
        const ImVec2 available = ImGui::GetContentRegionAvail();
        const int width = std::max(1, static_cast<int>(available.x));
        const int height = std::max(1, static_cast<int>(available.y));
        ResizeViewport(width, height);
        viewport_->SetScene(document_->GetScene());
        ImGui::Image(texture_.Get(), ImVec2(static_cast<float>(width), static_cast<float>(height)), ImVec2(0,0), ImVec2(1,1));
        const ImVec2 topLeft = ImGui::GetItemRectMin();
        if (ImGui::BeginDragDropTarget())
        {
            if (const ImGuiPayload* payload=ImGui::AcceptDragDropPayload("HELL_RESOURCE"))
            {
                const String name(static_cast<const char*>(payload->Data));
                if (GetExtension(name)==".mdl")
                {
                    const ImVec2 mouse=ImGui::GetIO().MousePos;
                    const Ray ray=camera_->GetScreenRay((mouse.x-topLeft.x)/width,(mouse.y-topLeft.y)/height);
                    PODVector<RayQueryResult> hits; RayOctreeQuery query(hits,ray,RAY_TRIANGLE,300,DRAWABLE_GEOMETRY);
                    document_->GetScene()->GetComponent<Octree>()->RaycastSingle(query);
                    float distance=hits.Empty() ? 10.0f : hits[0].distance_;
                    if (hits.Empty() && std::abs(ray.direction_.y_)>.0001f)
                    { const float ground=-ray.origin_.y_/ray.direction_.y_; if (ground>0 && ground<300) distance=ground; }
                    if (document_->AddModel(name,ray.origin_+ray.direction_*distance)) { status_="Model placed"; focusDetails_=true; }
                    else status_="Model could not be loaded";
                }
            }
            ImGui::EndDragDropTarget();
        }
        const bool hovered = ImGui::IsItemHovered();
        ImGuiIO& io = ImGui::GetIO();
        if (hovered && !gizmoEditing_ && !io.WantTextInput && !ImGui::IsAnyItemActive())
        {
            if (ImGui::IsKeyPressed(ImGuiKey_F, false)) FocusSelection();
            if (!ImGui::IsMouseDown(1) && !io.KeyCtrl && !io.KeyAlt && !io.KeySuper)
            {
                if (ImGui::IsKeyPressed(ImGuiKey_Q, false)) tool_ = Hell::TransformTool::Select;
                if (ImGui::IsKeyPressed(ImGuiKey_W, false)) tool_ = Hell::TransformTool::Move;
                if (ImGui::IsKeyPressed(ImGuiKey_E, false)) tool_ = Hell::TransformTool::Rotate;
                if (ImGui::IsKeyPressed(ImGuiKey_R, false)) tool_ = Hell::TransformTool::Scale;
                if (ImGui::IsKeyPressed(ImGuiKey_X, false)) localGizmo_ = !localGizmo_;
            }
        }
        SelectionOverlay(topLeft, width, height);
        const bool gizmoBlocksMouse = DrawGizmo(topLeft, width, height, hovered);
        if (!hovered || gizmoBlocksMouse)
            return;
        if (ImGui::IsMouseClicked(0))
        {
            const Ray ray = camera_->GetScreenRay((io.MousePos.x - topLeft.x) / width, (io.MousePos.y - topLeft.y) / height);
            PODVector<RayQueryResult> results;
            RayOctreeQuery query(results, ray, RAY_TRIANGLE, 300.0f, DRAWABLE_GEOMETRY);
            document_->GetScene()->GetComponent<Octree>()->RaycastSingle(query);
            document_->Select(results.Empty() ? 0 : results[0].node_->GetID());
            ImGui::SetWindowFocus("Details");
        }
        if (ImGui::IsMouseDown(1))
        {
            yaw_ += io.MouseDelta.x * 0.2f;
            pitch_ = std::max(-89.0f, std::min(89.0f, pitch_ + io.MouseDelta.y * 0.2f));
            cameraNode_->SetRotation(Quaternion(pitch_, yaw_, 0));
            const float step = io.DeltaTime * (io.KeyShift ? 15.0f : 5.0f);
            if (ImGui::IsKeyDown(ImGuiKey_W)) cameraNode_->Translate(Vector3::FORWARD * step);
            if (ImGui::IsKeyDown(ImGuiKey_S)) cameraNode_->Translate(Vector3::BACK * step);
            if (ImGui::IsKeyDown(ImGuiKey_A)) cameraNode_->Translate(Vector3::LEFT * step);
            if (ImGui::IsKeyDown(ImGuiKey_D)) cameraNode_->Translate(Vector3::RIGHT * step);
            if (ImGui::IsKeyDown(ImGuiKey_Q)) cameraNode_->Translate(Vector3::DOWN * step);
            if (ImGui::IsKeyDown(ImGuiKey_E)) cameraNode_->Translate(Vector3::UP * step);
        }
        if (io.MouseWheel)
        {
            if (camera_->IsOrthographic()) camera_->SetOrthoSize(Clamp(camera_->GetOrthoSize()*std::pow(1.12f,-io.MouseWheel),.1f,10000.0f));
            else cameraNode_->Translate(Vector3::FORWARD * io.MouseWheel);
        }
    }

    void RefreshAssets()
    {
        assetDirs_.clear();
        assetFiles_.clear();
        selectedAsset_.Clear();
        FileSystem* fs = GetSubsystem<FileSystem>();
        const String folder = CanonicalPath(assetFolder_);
        if (!IsWithin(resourceRoot_, folder) || !fs->DirExists(folder))
        {
            status_ = "Cannot browse outside the resource folder.";
            return;
        }
        Vector<String> dirs, files;
        fs->ScanDir(dirs, folder, "*", SCAN_DIRS, false);
        fs->ScanDir(files, folder, "*", SCAN_FILES, false);
        for (const String& dir : dirs)
            if (dir != "." && dir != ".." && IsWithin(resourceRoot_, CanonicalPath(AddTrailingSlash(folder) + dir)))
                assetDirs_.push_back(dir);
        for (const String& file : files)
            if (IsWithin(resourceRoot_, CanonicalPath(AddTrailingSlash(folder) + file)))
                assetFiles_.push_back(file);
        std::sort(assetDirs_.begin(), assetDirs_.end());
        std::sort(assetFiles_.begin(), assetFiles_.end());
    }

    void MountResources()
    {
        FileSystem* fs = GetSubsystem<FileSystem>();
        String root = CanonicalPath(projectPath_);
        if (root.Empty() || !fs->DirExists(root))
        {
            status_ = "Choose an existing project or resource directory.";
            return;
        }
        if (fs->DirExists(AddTrailingSlash(root) + "Resources"))
            root = CanonicalPath(AddTrailingSlash(root) + "Resources");
        if (!resourceRoot_.Empty() && root != resourceRoot_)
        {
            status_ = "Restart the editor to change resource roots; this avoids mixing cached project assets.";
            return;
        }
        if (root.Length() >= sizeof(path_) - 256)
        {
            status_ = "Resource path is too long.";
            return;
        }
        if (resourceRoot_.Empty() && !GetSubsystem<ResourceCache>()->AddResourceDir(root))
        {
            status_ = "Unable to mount resource directory.";
            return;
        }
        resourceRoot_ = root;
        assets_->SetRoot(root);
        assetFolder_ = root;
        RefreshAssets();
        status_ = "Resources mounted. CoreData keeps priority. Select an asset for preview, or import a static OBJ.";
        RememberSession();
    }

    void AssetBrowser()
    {
        if (!ImGui::Begin("Content Browser", &showAssets_))
        {
            ImGui::End();
            return;
        }
        if (resourceRoot_.Empty())
        {
            if (ImGui::Button("Open Project")) projectDialog_=1;
            ImGui::SameLine(); if (ImGui::Button("New Project")) projectDialog_=2;
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::InputTextWithHint("##ProjectFolder", "/absolute/path/to/project", projectPath_, sizeof(projectPath_));
            if (ImGui::Button("Mount resources")) MountResources();

        }
        if (!resourceRoot_.Empty())
        {
            if (assets_->ConsumeRefresh()) RefreshAssets();
            if (ImGui::Button("Import model...")) { assets_->ShowImporter(status_); ImGui::SetWindowFocus("Asset details"); }
            ImGui::SameLine();
            if (ImGui::Button("New material")) { assets_->NewMaterial(status_); ImGui::SetWindowFocus("Asset details"); }
            ImGui::SameLine();
            if (ImGui::Button("Up") && assetFolder_ != resourceRoot_)
            {
                assetFolder_ = CanonicalPath(GetParentPath(AddTrailingSlash(assetFolder_)));
                RefreshAssets();
            }
            ImGui::SameLine();
            if (ImGui::Button("Refresh")) RefreshAssets();
            ImGui::SameLine();
            ImGui::SetNextItemWidth(-1);
            ImGui::InputTextWithHint("##AssetFilter", "Filter files...", assetFilter_, sizeof(assetFilter_));

            String nextFolder;
            ImGui::BeginChild("Asset listing",ImVec2(0,std::max(60.0f,ImGui::GetContentRegionAvail().y-25)),true);
            ImGui::BeginChild("Folders",ImVec2(165,0),true);
            if (ImGui::Selectable("Resources",assetFolder_==resourceRoot_)) nextFolder=resourceRoot_;
            for (const String& dir:assetDirs_)
                if (ImGui::Selectable(("> "+dir).CString())) nextFolder=CanonicalPath(AddTrailingSlash(assetFolder_)+dir);
            ImGui::EndChild(); ImGui::SameLine();
            ImGui::BeginChild("Files",ImVec2(0,0));
            const int columns=std::max(1,static_cast<int>(ImGui::GetContentRegionAvail().x/120));
            if (ImGui::BeginTable("Asset tiles",columns,ImGuiTableFlags_SizingStretchSame))
            {
                for (const String& file:assetFiles_)
                {
                    if (assetFilter_[0] && !file.Contains(assetFilter_,false)) continue;
                    ImGui::TableNextColumn(); ImGui::PushID(file.CString());
                    const ImVec2 origin=ImGui::GetCursorScreenPos(); const float tileWidth=ImGui::GetContentRegionAvail().x;
                    const bool clicked=ImGui::Selectable("##Asset",selectedAsset_==file,0,ImVec2(tileWidth,76));
                    const String extension=GetExtension(file);
                    const char* kind=extension==".mdl" ? "MODEL" : extension==".xml" ? "XML" : extension==".obj" ? "OBJ" : "ASSET";
                    auto* draw=ImGui::GetWindowDrawList();
                    draw->AddRectFilled(ImVec2(origin.x+5,origin.y+3),ImVec2(origin.x+tileWidth-5,origin.y+48),IM_COL32(59,61,65,255),2);
                    draw->AddText(ImVec2(origin.x+12,origin.y+18),IM_COL32(100,170,242,255),kind);
                    draw->PushClipRect(origin,ImVec2(origin.x+tileWidth,origin.y+76),true);
                    draw->AddText(ImVec2(origin.x+5,origin.y+54),ImGui::GetColorU32(ImGuiCol_Text),file.CString()); draw->PopClipRect();
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s",file.CString());
                    if (clicked)
                    {
                        selectedAsset_=file; assets_->Select((AddTrailingSlash(assetFolder_)+file).Substring(AddTrailingSlash(resourceRoot_).Length()),status_);
                        ImGui::SetWindowFocus("Asset details");
                    }
                    if (ImGui::BeginDragDropSource())
                    { const String resource=(AddTrailingSlash(assetFolder_)+file).Substring(AddTrailingSlash(resourceRoot_).Length()); ImGui::SetDragDropPayload("HELL_RESOURCE",resource.CString(),resource.Length()+1); ImGui::TextUnformatted(file.CString()); ImGui::EndDragDropSource(); }
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
            ImGui::EndChild(); ImGui::EndChild();
            if (!nextFolder.Empty())
            {
                assetFolder_ = nextFolder;
                RefreshAssets();
            }
            if (selectedAsset_.Empty()) ImGui::TextDisabled("%s",assetFolder_==resourceRoot_ ? "/" : assetFolder_.Substring(resourceRoot_.Length()).CString());
            if (!selectedAsset_.Empty())
            {
                ImGui::TextUnformatted(selectedAsset_.CString());
                ImGui::SameLine();
                if (GetExtension(selectedAsset_) == ".xml" && !selectedAsset_.EndsWith(".import.xml") &&
                    !assets_->IsMaterial((AddTrailingSlash(assetFolder_) + selectedAsset_).Substring(AddTrailingSlash(resourceRoot_).Length())) && ImGui::Button("Open XML scene"))
                {
                    const String candidate = CanonicalPath(AddTrailingSlash(assetFolder_) + selectedAsset_);
                    if (!IsWithin(resourceRoot_, candidate) || candidate.Length() >= sizeof(path_))
                        status_ = "Invalid scene path.";
                    else
                    {
                        pendingScene_ = candidate;
                        RequestAction(PendingAction::OpenScene);
                    }
                }
            }
        }
        ImGui::End();
    }

    void Workspace(float width, float height, float top, float footer)
    {
        ImGui::SetNextWindowPos(ImVec2(0, top));
        ImGui::SetNextWindowSize(ImVec2(width, std::max(1.0f, height - top - footer)));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
        ImGui::Begin("Workspace", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoDocking |
            ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoSavedSettings);
        ImGui::PopStyleVar(2);
        const ImGuiID id = ImGui::GetID("HellWorkspace");
        if (resetLayout_ || !ImGui::DockBuilderGetNode(id))
        {
            ImGui::DockBuilderRemoveNode(id);
            ImGui::DockBuilderAddNode(id, ImGuiDockNodeFlags_DockSpace);
            ImGui::DockBuilderSetNodeSize(id, ImGui::GetWindowSize());
            ImGuiID center = id;
            ImGuiID right=ImGui::DockBuilderSplitNode(center,ImGuiDir_Right,.25f,nullptr,&center);
            const ImGuiID outliner=ImGui::DockBuilderSplitNode(right,ImGuiDir_Up,.33f,nullptr,&right);
            ImGuiID bottom=ImGui::DockBuilderSplitNode(center,ImGuiDir_Down,.29f,nullptr,&center);

            ImGui::DockBuilderDockWindow("Outliner",outliner);
            ImGui::DockBuilderDockWindow("Details",right);
            ImGui::DockBuilderDockWindow("Viewport",center);
            ImGui::DockBuilderDockWindow("Content Browser",bottom);
            ImGui::DockBuilderDockWindow("Console",bottom);
            ImGui::DockBuilderDockWindow("Scene",bottom);
            ImGui::DockBuilderDockWindow("Asset details",right);
            ImGui::DockBuilderFinish(id);
            resetLayout_ = false; focusContent_=true;
        }
        ImGui::DockSpace(id, ImVec2(0, 0));
        ImGui::End();
    }

    void Panel(const char* name)
    {
        ImGui::Begin(name, nullptr, ImGuiWindowFlags_NoCollapse);
    }

    void Draw(StringHash, VariantMap&)
    {
        if (!ImGui::IsAnyItemActive() && !gizmoEditing_)
            document_->FinishEdit();
        ImGuiIO& io = ImGui::GetIO();
        if (!io.WantTextInput && !ImGui::IsAnyItemActive() && !gizmoEditing_ && !ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId))
        {
            if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S, false)) SaveScene(io.KeyShift);
            if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_O, false)) sceneDialog_=1;
            if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Z, false))
            {
                if (io.KeyShift) document_->Redo();
                else document_->Undo();
            }
            if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Y, false)) document_->Redo();
            if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_D, false)) document_->DuplicateSelection();
            if (ImGui::IsKeyPressed(ImGuiKey_Delete, false)) document_->DeleteSelection();
        }
        const float width = ImGui::GetIO().DisplaySize.x;
        const float height = ImGui::GetIO().DisplaySize.y;
        if (ImGui::BeginMainMenuBar())
        {
            ImGui::BeginDisabled(gizmoEditing_);
            if (ImGui::BeginMenu("Scene"))
            {
                if (ImGui::MenuItem("New")) RequestAction(PendingAction::NewScene);
                if (ImGui::MenuItem("Save", "Ctrl+S")) SaveScene();
                if (ImGui::MenuItem("Open...", "Ctrl+O")) sceneDialog_=1;
                if (ImGui::MenuItem("Save As...", "Ctrl+Shift+S")) SaveScene(true);
                if (ImGui::BeginMenu("Recent scenes"))
                {
                    for (const auto& file:session_.recentScenes) if (ImGui::MenuItem(file.CString())) { pendingScene_=file; RequestAction(PendingAction::OpenScene); }
                    ImGui::EndMenu();
                }
                if (ImGui::MenuItem("Quit")) RequestAction(PendingAction::Quit);
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("Project"))
            {
                if (ImGui::MenuItem("Create...")) projectDialog_=2;
                if (ImGui::MenuItem("Open...")) projectDialog_=1;
                if (ImGui::BeginMenu("Recent projects"))
                {
                    for (const auto& file:session_.recentProjects) if (ImGui::MenuItem(file.CString()))
                    { if (Hell::ReadProject(context_,file,pendingProject_,status_)) RequestAction(PendingAction::OpenProject); }
                    ImGui::EndMenu();
                }
                if (ImGui::MenuItem("Set current scene as startup",nullptr,false,!project_.file.Empty() && path_[0] && !document_->IsDirty()))
                { if (Hell::SetStartupScene(context_,project_,path_,status_)) status_="Project startup scene updated."; }
                ImGui::TextDisabled("%s",project_.name.Empty() ? "No project file" : project_.name.CString());
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("Edit"))
            {
                if (ImGui::MenuItem("Undo", "Ctrl+Z")) document_->Undo();
                if (ImGui::MenuItem("Redo", "Ctrl+Y")) document_->Redo();
                if (ImGui::MenuItem("Duplicate", "Ctrl+D")) document_->DuplicateSelection();
                if (ImGui::MenuItem("Delete", "Delete")) document_->DeleteSelection();
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("Create"))
            {
                CreateMenu();
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("View"))
            {
                if (ImGui::MenuItem("Reset camera")) ResetCamera();
                if (ImGui::MenuItem("Content Browser")) { showAssets_=true; focusContent_=true; }
                if (ImGui::MenuItem("Reset workspace")) resetLayout_ = true;
                ImGui::EndMenu();
            }

            ImGui::EndDisabled();
            ImGui::EndMainMenuBar();
        }
        const float menuHeight = ImGui::GetFrameHeight();
        const float toolbarHeight = 38;
        const float footerHeight = ImGui::GetFrameHeight() + 6;
        ImGui::SetNextWindowPos(ImVec2(0, menuHeight));
        ImGui::SetNextWindowSize(ImVec2(width, toolbarHeight));
        ImGui::Begin("Toolbar", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::BeginDisabled(gizmoEditing_);
        ImGui::AlignTextToFramePadding();
        if (ImGui::Button("Save")) SaveScene();
        ImGui::SameLine();
        if (ImGui::Button("+ Add")) ImGui::OpenPopup("Quick create");
        if (ImGui::BeginPopup("Quick create")) { CreateMenu(); ImGui::EndPopup(); }
        ImGui::SameLine();
        if (ImGui::Button("Content")) { showAssets_=true; focusContent_=true; }
        ImGui::SameLine();
        if (ImGui::Button("Undo")) document_->Undo();
        ImGui::SameLine();
        if (ImGui::Button("Redo")) document_->Redo();
        ImGui::SameLine(std::max(ImGui::GetCursorPosX(),width*.46f));
        if (!play_.IsRunning())
        {
            ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(.16f,.36f,.58f,1));
            if (ImGui::Button("Play",ImVec2(70,0))) StartPlay();
            ImGui::PopStyleColor();
        }
        else if (ImGui::Button("Stop",ImVec2(70,0))) { play_.RequestStop(); status_=play_.Status().c_str(); }
        ImGui::SameLine();
        ImGui::TextDisabled("%s%s",path_[0] ? GetFileNameAndExtension(path_).CString() : "Untitled",document_->IsDirty() ? " *" : "");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s",path_[0] ? path_ : "Save to choose a scene path");
        if (!project_.name.Empty()) { ImGui::SameLine(std::max(ImGui::GetCursorPosX(),width-220)); ImGui::TextDisabled("%s",project_.name.CString()); }
        ImGui::EndDisabled();
        ImGui::End();
        Workspace(width, height, menuHeight + toolbarHeight, footerHeight);
        ImGui::BeginDisabled(gizmoEditing_);
        Panel("Outliner");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##HierarchySearch", "Search nodes...", hierarchyFilter_, sizeof(hierarchyFilter_));
        if (ImGui::Button("+ Add")) ImGui::OpenPopup("Create object");
        if (ImGui::BeginPopup("Create object")) { CreateMenu(); ImGui::EndPopup(); }
        ImGui::SameLine(); ImGui::TextDisabled("%u objects",document_->GetScene()->GetNumChildren(true));
        if (ImGui::Selectable("World", document_->GetSelection() == document_->GetScene()))
        { document_->Select(document_->GetScene()->GetID()); focusDetails_=true; }
        NodeDropTarget(document_->GetScene());
        for (const SharedPtr<Node>& child : document_->GetScene()->GetChildren()) DrawTree(child);
        if (reparentNode_) { status_=document_->Reparent(reparentNode_,reparentTarget_) ? "Object reparented" : "Cannot reparent: cycle, unchanged parent, or unsupported parent scale"; reparentNode_=0; }
        if (treeAction_) { document_->Select(treeNode_); if (treeAction_==1) document_->DuplicateSelection(); else if (treeAction_==2) document_->DeleteSelection(); else FocusSelection(); treeAction_=0; }
        ImGui::End();
        Panel("Details");
        Inspector();
        ImGui::End();
        ImGui::EndDisabled();
        Panel("Viewport");
        SceneView();
        ImGui::End();
        ImGui::BeginDisabled(gizmoEditing_);
        Panel("Scene");
        ImGui::TextWrapped("%s%s",path_[0] ? path_ : "Untitled scene",document_->IsDirty() ? " *" : "");
        if (ImGui::Button("Open")) sceneDialog_=1;
        ImGui::SameLine(); if (ImGui::Button("Save")) SaveScene();
        ImGui::SameLine(); if (ImGui::Button("Save As")) SaveScene(true);
        ImGui::Separator(); ImGui::TextWrapped("%s",status_.CString());
        ImGui::End();
        if (showAssets_) AssetBrowser();
        assets_->Draw(*document_,status_);
        DrawConsole();
        if (focusDetails_ && !ImGui::IsMouseDown(0)) { ImGui::SetWindowFocus("Details"); focusDetails_=false; }
        if (focusContent_) { ImGui::SetWindowFocus("Details"); ImGui::SetWindowFocus("Content Browser"); focusContent_=false; }
        ImGui::EndDisabled();
        ImGui::SetNextWindowPos(ImVec2(0, height - footerHeight));
        ImGui::SetNextWindowSize(ImVec2(width, footerHeight));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10, 3));
        ImGui::Begin("Status bar", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::PopStyleVar();
        ImGui::TextDisabled("%.0f FPS  |  %s  |", io.Framerate, play_.IsRunning() ? "Player running" : "Edit mode");
        ImGui::SameLine();
        ImGui::TextUnformatted(status_.CString());
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s",status_.CString());
        ImGui::End();
        if (action_ != PendingAction::None)
        {
            if (!document_->IsDirty() && !assets_->IsDirty())
            {
                const auto action = action_;
                action_ = PendingAction::None;
                ApplyAction(action);
            }
            else
                ImGui::OpenPopup("Unsaved changes");
        }
        ImGui::SetNextWindowPos(ImVec2(width*.5f,height*.5f),ImGuiCond_Appearing,ImVec2(.5f,.5f));
        ImGui::SetNextWindowSize(ImVec2(560,180),ImGuiCond_Appearing);
        if (ImGui::BeginPopupModal("Unsaved changes", nullptr, ImGuiWindowFlags_NoResize))
        {
            ImGui::TextWrapped("%s",assets_->IsDirty() ? "Save scene and staged material before continuing? Material save replaces its output file." : "Save scene changes before continuing?");
            if (ImGui::Button("Save and continue"))
            {
                if (assets_->SaveConfirmed(status_))
                {
                    const auto next=action_; action_=PendingAction::None;
                    if (SaveScene()) ApplyAction(next); else if (sceneDialog_) resumeAction_=next;
                    ImGui::CloseCurrentPopup();
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Discard"))
            {
                const auto action = action_;
                action_ = PendingAction::None;
                if (assets_->IsDirty()) { assets_.reset(new Hell::AssetWorkspace(context_)); assets_->SetRoot(resourceRoot_); }
                ApplyAction(action);
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel"))
            {
                action_ = PendingAction::None;
                pendingScene_.Clear();
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        WorkspaceDialogs();
        if (smokeTest_ && ++frames_ >= 12)
        {
            std::puts("HELL_EDITOR_SMOKE_OK");
            quit_ = true;
        }
    }

#ifdef HELL_EDITOR_SELF_TESTS
    void RunAssetTests()
    {
        exitCode_ = RunAssetChecks(context_);
        engine_->Exit();
    }

    void RunGizmoTests()
    {
        exitCode_ = RunGizmoChecks(context_);
        engine_->Exit();
    }

    void RunTests()
    {
        unsigned failures = 0;
        const auto check = [&failures](bool condition, const char* name) {
            if (!condition) { std::fprintf(stderr, "FAIL: %s\n", name); ++failures; }
        };
        SceneDocument& doc = *document_;
        check(doc.GetScene()->GetNumChildren() == 3, "starter scene");
        const std::string original = doc.Snapshot();
        Node* node = doc.AddNode(false);
        const unsigned id = node->GetID();
        doc.BeginEdit();
        node->SetPosition(Vector3(2,3,4));
        doc.FinishEdit();
        check(doc.Undo() && doc.GetScene()->GetNode(id)->GetPosition() == Vector3::ZERO, "transform undo");
        check(doc.Redo() && doc.GetScene()->GetNode(id)->GetPosition() == Vector3(2,3,4), "transform redo");
        doc.Select(id);
        doc.DeleteSelection();
        check(!doc.GetScene()->GetNode(id), "delete node");
        check(doc.Undo() && doc.GetScene()->GetNode(id), "undo deletion");
        const std::string beforeInvalidLoad = doc.Snapshot();
        check(!doc.Restore("this is not XML") && doc.Snapshot() == beforeInvalidLoad, "invalid load preserves scene");
        const String testPath = GetSubsystem<FileSystem>()->GetAppPreferencesDir("HellEngine", "Editor") + "selftest-" + String(static_cast<int>(getpid())) + ".xml";
        check(doc.Save(testPath), "save scene");
        doc.AddNode(false);
        check(doc.Load(testPath) && doc.GetScene()->GetNode(id) && !doc.IsDirty(), "load scene");
        doc.Select(id);
        doc.BeginEdit();
        doc.GetSelection()->SetPosition(Vector3(8,8,8));
        doc.FinishEdit();
        check(doc.Save(testPath) && doc.Load(testPath) && doc.GetScene()->GetNode(id)->GetPosition() == Vector3(8,8,8), "replace existing scene file");
        GetSubsystem<FileSystem>()->Delete(testPath);
        check(doc.Restore(original) && doc.GetScene()->GetNumChildren() == 3, "restore starter scene");
        Node* cube = doc.GetScene()->GetChild("Cube");
        check(cube && cube->GetComponent<CustomGeometry>() && cube->GetComponent<CustomGeometry>()->GetNumVertices(0) == 36, "geometry survives XML round trip");
        doc.Select(cube->GetID());
        Node* copy = doc.DuplicateSelection();
        const unsigned copyId = copy ? copy->GetID() : 0;
        check(copy && copy->GetName() == "Cube Copy" && copy->GetComponent<CustomGeometry>() && copy->GetComponent<CustomGeometry>()->GetNumVertices(0) == 36, "duplicate geometry");
        check(doc.Undo() && !doc.GetScene()->GetNode(copyId), "undo duplicate");
        check(doc.Redo() && doc.GetScene()->GetNode(copyId), "redo duplicate");
        Node* lightNode = doc.GetScene()->GetChild("Directional Light");
        doc.BeginEdit();
        lightNode->GetComponent<Light>()->SetBrightness(2.5f);
        doc.FinishEdit();
        check(doc.Undo() && doc.GetScene()->GetChild("Directional Light")->GetComponent<Light>()->GetBrightness() == 1.0f, "undo light property");
        check(doc.Redo() && doc.GetScene()->GetChild("Directional Light")->GetComponent<Light>()->GetBrightness() == 2.5f, "redo light property");
        check(IsWithin("/project/Resources", "/project/Resources/Scenes/test.xml"), "resource child accepted");
        check(!IsWithin("/project/Resources", "/project/Resources-other/test.xml"), "resource prefix collision rejected");
        check(!IsWithin(String::EMPTY, "/tmp/test.xml"), "empty resource root rejected");
        check(CanonicalPath("/this-path-does-not-exist-hell-editor").Empty(), "missing canonical path rejected");
        doc.Select(doc.GetScene()->GetChild("Cube")->GetID());
        Component* added = doc.AddComponent("Light");
        check(added && !doc.AddComponent("Light"), "add component and reject duplicate");
        const unsigned componentNode = doc.GetSelection()->GetID();
        check(doc.Undo() && !doc.GetScene()->GetNode(componentNode)->GetComponent<Light>(), "undo add component");
        check(doc.Redo() && doc.GetScene()->GetNode(componentNode)->GetComponent<Light>(), "redo add component");
        doc.Select(componentNode);
        Component* reflected = doc.GetSelection()->GetComponent<Light>();
        doc.BeginEdit();
        reflected->SetAttribute("Brightness Multiplier", 4.0f);
        reflected->ApplyAttributes();
        doc.FinishEdit();
        check(doc.Undo() && doc.GetSelection()->GetComponent<Light>()->GetBrightness() == 1.0f, "undo reflected attribute");
        check(doc.Redo() && doc.GetSelection()->GetComponent<Light>()->GetBrightness() == 4.0f, "redo reflected attribute");
        doc.RemoveComponent(doc.GetSelection()->GetComponent<Light>());
        check(!doc.GetSelection()->GetComponent<Light>(), "remove component");
        check(doc.Undo() && doc.GetSelection()->GetComponent<Light>(), "undo remove component");
        if (!failures)
            std::puts("HELL_EDITOR_SCENE_TESTS_OK: 27 checks passed");
        exitCode_ = failures ? 1 : 0;
        engine_->Exit();
    }

#endif

    Hell::TransformTool tool_ = Hell::TransformTool::Move;
    bool localGizmo_ = false;
    bool snapGizmo_ = false;
    bool gizmoEditing_ = false;
    bool gizmoCancelled_ = false;
    bool gizmoSelfTest_ = false;
    bool assetSelfTest_ = false;
    bool projectSelfTest_ = false;
    bool authoringSelfTest_ = false;
    std::unique_ptr<Hell::AssetWorkspace> assets_;
    unsigned gizmoNode_ = 0;
    float moveSnap_ = 0.5f;
    float rotateSnap_ = 15.0f;
    float scaleSnap_ = 0.1f;
    PlaySession play_;
    std::unique_ptr<SceneDocument> document_;
    SharedPtr<Node> cameraNode_;
    Camera* camera_ = nullptr;
    SharedPtr<Viewport> viewport_;
    SharedPtr<Texture2D> texture_;
    Hell::ProjectInfo project_, pendingProject_;
    Hell::WorkspaceSession session_;
    String sessionPath_;
    char sceneInput_[1024]={}, projectInput_[1024]={}, projectName_[129]="New project";
    int sceneDialog_=0, projectDialog_=0;
    PendingAction resumeAction_=PendingAction::None;
    bool replaceScene_=false;
    String resourceRoot_;
    String assetFolder_;
    String selectedAsset_;
    String pendingScene_;
    std::vector<String> assetDirs_;
    std::vector<String> assetFiles_;
    char projectPath_[1024] = {};
    bool showAssets_ = true;
    bool resetLayout_ = false;
    bool focusContent_=false,focusDetails_=false;
    struct ConsoleLine { String text; int level; };
    std::vector<ConsoleLine> console_;
    char logSearch_[128]={},componentSearch_[128]={};
    int logLevel_=0;
    bool logFollow_=true,showStats_=false;
    unsigned reparentNode_=0,reparentTarget_=0,treeNode_=0;
    int treeAction_=0;
    int viewMode_=0;
    char attributeFilter_[128] = {};
    char hierarchyFilter_[128] = {};
    char assetFilter_[128] = {};
    String iniPath_;
    String status_;
    char path_[1024] = {};
    int width_ = 0;
    int height_ = 0;
    PendingAction action_ = PendingAction::None;
    unsigned frames_ = 0;
    float yaw_ = 0;
    float pitch_ = 0;
    bool quit_ = false;
    bool selfTest_ = false;
    bool smokeTest_ = false;
};

ATOMIC_DEFINE_APPLICATION_MAIN(HellEditor)
