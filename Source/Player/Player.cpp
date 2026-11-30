#include <Atomic/Engine/Application.h>
#include <Atomic/Engine/EngineDefs.h>
#include <Atomic/Core/CoreEvents.h>
#include <Atomic/Core/ProcessUtils.h>
#include <Atomic/Core/StringUtils.h>
#include <Atomic/Graphics/Camera.h>
#include <Atomic/Graphics/Octree.h>
#include <Atomic/Graphics/Renderer.h>
#include <Atomic/Graphics/Viewport.h>
#include <Atomic/Input/Input.h>
#include <Atomic/IO/File.h>
#include <Atomic/IO/FileSystem.h>
#include <Atomic/Resource/ResourceCache.h>
#include <Atomic/Resource/XMLFile.h>
#include <Atomic/Scene/Scene.h>
#include <algorithm>
#include <cstdio>
#include <imgui.h>

using namespace Atomic;

class HellPlayer : public Application
{
    ATOMIC_OBJECT(HellPlayer, Application);
public:
    explicit HellPlayer(Context* context) : Application(context) {}

    void Setup() override
    {
        const Vector<String>& args = GetArguments();
        for (unsigned i = 0; i < args.Size(); ++i)
        {
            if (args[i] == "--headless-check") headless_ = true;
            else if (args[i] == "--smoke-test") smoke_ = true;
            else if (args[i] == "--scene" && i + 1 < args.Size()) scenePath_ = args[++i];
            else if (args[i] == "--resources" && i + 1 < args.Size()) resources_ = args[++i];
            else if (args[i] == "--camera-position" && i + 1 < args.Size()) position_ = ToVector3(args[++i]);
            else if (args[i] == "--camera-rotation" && i + 1 < args.Size()) rotation_ = ToQuaternion(args[++i]);
            else invalidArgs_ = true;
        }
        FileSystem* fs = GetSubsystem<FileSystem>();
        engineParameters_[EP_HEADLESS] = headless_;
        engineParameters_[EP_SOUND] = false;
        engineParameters_[EP_FULL_SCREEN] = false;
        engineParameters_[EP_WINDOW_TITLE] = "Hell Player | Escape: close | RMB + WASD/QE: fly";
        engineParameters_[EP_WINDOW_WIDTH] = 1100;
        engineParameters_[EP_WINDOW_HEIGHT] = 720;
        engineParameters_[EP_WINDOW_RESIZABLE] = true;
        engineParameters_[EP_LOG_NAME] = fs->GetAppPreferencesDir("HellEngine", "Editor") + "HellPlayer.log";
        engineParameters_[EP_RESOURCE_PREFIX_PATHS] = "";
        engineParameters_[EP_RESOURCE_PATHS] = fs->GetProgramDir() + "Resources/CoreData";
    }

    void Start() override
    {
        if (!headless_) ImGui::GetIO().IniFilename = nullptr;
        FileSystem* fs = GetSubsystem<FileSystem>();
        if (invalidArgs_ || scenePath_.Empty() || !fs->FileExists(scenePath_))
        {
            ErrorExit("Usage: HellPlayer --scene scene.xml [--resources resource-folder] [--headless-check] [--smoke-test]");
            return;
        }
        if (!resources_.Empty() && (!fs->DirExists(resources_) || !GetSubsystem<ResourceCache>()->AddResourceDir(resources_)))
        {
            ErrorExit("Unable to mount player resources.");
            return;
        }
        File file(context_, scenePath_, FILE_READ);
        XMLFile xml(context_);
        scene_ = new Scene(context_);
        if (!file.IsOpen() || !file.GetSize() || file.GetSize() > 32 * 1024 * 1024 ||
            !xml.Load(file) || xml.GetRoot().GetName() != "scene" || !scene_->LoadXML(xml.GetRoot()))
        {
            ErrorExit("Unable to load player scene.");
            return;
        }
        if (!scene_->GetComponent<Octree>()) scene_->CreateComponent<Octree>();
        scene_->SetUpdateEnabled(true);
        if (headless_)
        {
            std::puts("HELL_PLAYER_SCENE_OK");
            engine_->Exit();
            return;
        }
        PODVector<Camera*> cameras;
        scene_->GetComponents<Camera>(cameras, true);
        for (Camera* candidate : cameras)
            if (candidate->IsEnabledEffective())
            {
                camera_ = candidate;
                break;
            }
        if (!camera_)
        {
            fallback_ = new Node(context_);
            fallback_->SetPosition(position_);
            fallback_->SetRotation(rotation_);
            camera_ = fallback_->CreateComponent<Camera>();
            camera_->SetFarClip(300.0f);
        }
        yaw_ = camera_->GetNode()->GetWorldRotation().YawAngle();
        pitch_ = camera_->GetNode()->GetWorldRotation().PitchAngle();
        GetSubsystem<Renderer>()->SetViewport(0, new Viewport(context_, scene_, camera_));
        GetSubsystem<Input>()->SetMouseVisible(true);
        engine_->SetMaxFps(60);
        SubscribeToEvent(E_BEGINFRAME, ATOMIC_HANDLER(HellPlayer, BeginFrame));
        SubscribeToEvent(E_UPDATE, ATOMIC_HANDLER(HellPlayer, Update));
    }

    void Stop() override
    {
        if (Renderer* renderer = GetSubsystem<Renderer>()) renderer->SetViewport(0, nullptr);
        scene_.Reset();
        fallback_.Reset();
    }

private:
    void BeginFrame(StringHash, VariantMap&)
    {
        if (quit_ || (smoke_ && ++frames_ >= 12))
        {
            if (smoke_) std::puts("HELL_PLAYER_SMOKE_OK");
            engine_->Exit();
        }
    }

    void Update(StringHash, VariantMap& args)
    {
        Input* input = GetSubsystem<Input>();
        if (input->GetKeyPress(KEY_ESCAPE)) quit_ = true;
        if (!input->GetMouseButtonDown(MOUSEB_RIGHT)) return;
        Node* cameraNode = camera_->GetNode();
        const IntVector2 motion = input->GetMouseMove();
        yaw_ += motion.x_ * 0.2f;
        pitch_ = std::max(-89.0f, std::min(89.0f, pitch_ + motion.y_ * 0.2f));
        cameraNode->SetWorldRotation(Quaternion(pitch_, yaw_, 0));
        const float step = args[Update::P_TIMESTEP].GetFloat() * 5.0f;
        if (input->GetKeyDown(KEY_W)) cameraNode->Translate(Vector3::FORWARD * step);
        if (input->GetKeyDown(KEY_S)) cameraNode->Translate(Vector3::BACK * step);
        if (input->GetKeyDown(KEY_A)) cameraNode->Translate(Vector3::LEFT * step);
        if (input->GetKeyDown(KEY_D)) cameraNode->Translate(Vector3::RIGHT * step);
        if (input->GetKeyDown(KEY_Q)) cameraNode->Translate(Vector3::DOWN * step);
        if (input->GetKeyDown(KEY_E)) cameraNode->Translate(Vector3::UP * step);
    }

    SharedPtr<Scene> scene_;
    SharedPtr<Node> fallback_;
    Camera* camera_ = nullptr;
    String scenePath_;
    String resources_;
    Vector3 position_{7, 5, -9};
    Quaternion rotation_{25, -38, 0};
    float yaw_ = 0;
    float pitch_ = 0;
    unsigned frames_ = 0;
    bool headless_ = false;
    bool smoke_ = false;
    bool invalidArgs_ = false;
    bool quit_ = false;
};

ATOMIC_DEFINE_APPLICATION_MAIN(HellPlayer)
