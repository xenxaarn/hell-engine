#pragma once
#include <imgui.h>
#include <ImGuizmo.h>
#include "../../Source/Editor/GizmoTransform.h"

// Exercise the actual vendor hit testing and drag maths, not only matrix conversion.
inline int RunGizmoInteractionChecks(Atomic::Camera* camera, Atomic::Node* cameraNode)
{
    using namespace Atomic;
    int failures = 0, checks = 0;
    const auto check = [&](bool ok, const char* name) {
        ++checks;
        if (!ok) { ++failures; std::fprintf(stderr, "FAIL: %s\n", name); }
    };
    ImGuiContext* previous = ImGui::GetCurrentContext();
    ImGuiContext* testContext = ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(1000,800);
    io.DeltaTime = 1.0f/60.0f;
    unsigned char* pixels; int fontWidth, fontHeight;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &fontWidth, &fontHeight);
    cameraNode->SetPosition(Vector3(0,0,-10));
    cameraNode->SetRotation(Quaternion::IDENTITY);
    camera->SetAspectRatio(800.0f/600.0f);
    const Matrix4 view = Hell::ToGizmoMatrix(camera->GetView().ToMatrix4());
    const Matrix4 projection = Hell::ToGizmoMatrix(camera->GetProjection());
    Matrix4 model = Matrix4::IDENTITY;
    const auto frame = [&](float x, float y, bool down, ImGuizmo::OPERATION operation, ImGuizmo::MODE mode, const float* snap) {
        io.AddMousePosEvent(x,y);
        io.AddMouseButtonEvent(0,down);
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0,0));
        ImGui::SetNextWindowSize(io.DisplaySize);
        ImGui::Begin("Gizmo interaction test", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove);
        ImGuizmo::SetDrawlist(ImGui::GetWindowDrawList());
        ImGuizmo::SetRect(100,100,800,600);
        ImGuizmo::SetOrthographic(false);
        ImGuizmo::SetID(7);
        const bool changed = ImGuizmo::Manipulate(view.Data(), projection.Data(), operation, mode, const_cast<float*>(model.Data()), nullptr, snap);
        ImGui::End();
        ImGui::Render();
        return changed;
    };
    const float snap[] = {0.5f,0.5f,0.5f};
    ImGuizmo::Enable(true);
    frame(535,400,false,ImGuizmo::TRANSLATE,ImGuizmo::WORLD,snap);
    frame(535,400,true,ImGuizmo::TRANSLATE,ImGuizmo::WORLD,snap);
    check(ImGuizmo::IsUsing(), "actual move handle hit test");
    frame(590,400,true,ImGuizmo::TRANSLATE,ImGuizmo::WORLD,snap);
    frame(590,400,false,ImGuizmo::TRANSLATE,ImGuizmo::WORLD,snap);
    const Vector3 moved = Matrix3x4(Hell::GizmoMatrix(model.Data())).Translation();
    check(moved.x_ > 0.1f && Abs(moved.y_) < 0.001f && Abs(moved.z_) < 0.001f, "actual axis drag constrained to X");
    check(Abs(moved.x_/0.5f - Round(moved.x_/0.5f)) < 0.001f, "actual translation snap increment");
    check(!ImGuizmo::IsUsing(), "release ends vendor drag");
    model = Hell::ToGizmoMatrix(Matrix3x4(Vector3::ZERO, Quaternion(90,Vector3::FORWARD), Vector3::ONE).ToMatrix4());
    frame(500,365,false,ImGuizmo::TRANSLATE,ImGuizmo::LOCAL,nullptr);
    frame(500,365,true,ImGuizmo::TRANSLATE,ImGuizmo::LOCAL,nullptr);
    check(ImGuizmo::IsUsing(), "rotated local handle hit test");
    frame(500,315,true,ImGuizmo::TRANSLATE,ImGuizmo::LOCAL,nullptr);
    frame(500,315,false,ImGuizmo::TRANSLATE,ImGuizmo::LOCAL,nullptr);
    const Vector3 localMoved = Matrix3x4(Hell::GizmoMatrix(model.Data())).Translation();
    check(localMoved.y_ > 0.1f && Abs(localMoved.x_) < 0.001f, "local X axis follows node rotation");
    model = Matrix4::IDENTITY;
    frame(535,400,false,ImGuizmo::SCALE,ImGuizmo::LOCAL,nullptr);
    frame(535,400,true,ImGuizmo::SCALE,ImGuizmo::LOCAL,nullptr);
    check(ImGuizmo::IsUsing(), "actual scale handle hit test");
    frame(565,400,true,ImGuizmo::SCALE,ImGuizmo::LOCAL,nullptr);
    frame(565,400,false,ImGuizmo::SCALE,ImGuizmo::LOCAL,nullptr);
    Vector3 position, scale; Quaternion rotation;
    Matrix3x4(Hell::GizmoMatrix(model.Data())).Decompose(position,rotation,scale);
    check(scale.x_ > 1.1f && Abs(scale.y_-1) < 0.001f, "actual axis scale drag");
    model = Matrix4::IDENTITY;
    const float scaleStep[] = {0.25f,0.25f,0.25f};
    frame(535,400,false,ImGuizmo::SCALE,ImGuizmo::LOCAL,scaleStep);
    frame(535,400,true,ImGuizmo::SCALE,ImGuizmo::LOCAL,scaleStep);
    frame(561,400,true,ImGuizmo::SCALE,ImGuizmo::LOCAL,scaleStep);
    frame(561,400,false,ImGuizmo::SCALE,ImGuizmo::LOCAL,scaleStep);
    Matrix3x4(Hell::GizmoMatrix(model.Data())).Decompose(position,rotation,scale);
    check(scale.x_ > 1.1f && Abs(scale.x_/0.25f - Round(scale.x_/0.25f)) < 0.001f, "actual scale snapping");
    model = Matrix4::IDENTITY;
    const float angleStep[] = {15,15,15};
    frame(540,400,false,ImGuizmo::ROTATE_Z,ImGuizmo::WORLD,angleStep);
    frame(540,400,true,ImGuizmo::ROTATE_Z,ImGuizmo::WORLD,angleStep);
    check(ImGuizmo::IsUsing(), "actual rotation ring hit test");
    frame(531,375,true,ImGuizmo::ROTATE_Z,ImGuizmo::WORLD,angleStep);
    frame(531,375,false,ImGuizmo::ROTATE_Z,ImGuizmo::WORLD,angleStep);
    Matrix3x4(Hell::GizmoMatrix(model.Data())).Decompose(position,rotation,scale);
    const Vector3 rotated = rotation * Vector3::RIGHT;
    const float angle = Atan2(rotated.y_,rotated.x_);
    check(Abs(angle) > 10 && Abs(angle/15 - Round(angle/15)) < 0.001f, "actual rotation drag and degree snapping");
    check(position.Length() < 0.001f && (scale-Vector3::ONE).Length() < 0.001f, "rotation drag preserves translation and scale");
    ImGuizmo::Enable(false);
    frame(500,400,true,ImGuizmo::TRANSLATE,ImGuizmo::WORLD,nullptr);
    check(!ImGuizmo::IsUsing(), "disabled gizmo does not capture camera input");
    frame(500,400,false,ImGuizmo::TRANSLATE,ImGuizmo::WORLD,nullptr);
    ImGui::DestroyContext(testContext);
    ImGui::SetCurrentContext(previous);
    std::printf("HELL_GIZMO_INTERACTION_TESTS: %d checks, %d failures\n",checks,failures);
    return failures;
}
