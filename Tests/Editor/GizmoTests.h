#pragma once
#include "../../Source/Editor/GizmoTransform.h"
#include "../../Source/Editor/SceneDocument.h"
#include <Atomic/Graphics/Camera.h>
#include <limits>
#include <unistd.h>
#include <cstdio>
#include "GizmoInteractionTests.h"

inline int RunGizmoChecks(Atomic::Context* context)
{
    using namespace Atomic;
    using namespace Hell;
    int failures = 0, checks = 0;
    const auto check = [&](bool ok, const char* name) {
        ++checks;
        if (!ok) { ++failures; std::fprintf(stderr, "FAIL: %s\n", name); }
    };
    const auto near = [](const Vector3& a, const Vector3& b) { return (a-b).Length() < 0.002f; };
    SceneDocument doc(context);
    Node* node = doc.GetSelection();
    check(CanManipulate(node), "starter node accepts gizmos");
    const Matrix4 initial = GizmoModel(node);
    const Matrix4 column = ToGizmoMatrix(initial);
    check(GizmoMatrix(column.Data()).Equals(initial), "column-major round trip");
    doc.BeginEdit();
    for (int i=1; i<=20; ++i)
        check(ApplyGizmoMatrix(node, Matrix3x4(Vector3(i,2,3), Quaternion::IDENTITY, Vector3::ONE).ToMatrix4(), TransformTool::Move), "drag sample");
    doc.FinishEdit();
    check(near(node->GetPosition(), Vector3(20,2,3)), "drag final position");
    check(doc.Undo() && near(doc.GetSelection()->GetPosition(), Vector3::ZERO), "drag is one undo action");
    check(!doc.Undo(), "drag did not create per-frame undo entries");
    check(doc.Redo() && near(doc.GetSelection()->GetPosition(), Vector3(20,2,3)), "drag redo");
    const std::string beforeCancel = doc.Snapshot();
    doc.BeginEdit();
    doc.GetSelection()->SetPosition(Vector3(99,99,99));
    check(doc.CancelEdit() && doc.Snapshot() == beforeCancel && doc.IsDirty(), "cancel restores dirty document");
    check(doc.Undo() && near(doc.GetSelection()->GetPosition(), Vector3::ZERO), "cancel leaves history intact");
    doc.New();
    doc.BeginEdit();
    doc.GetSelection()->SetScale(2);
    check(doc.CancelEdit() && !doc.IsDirty(), "cancel restores clean state");
    check(!doc.Undo(), "cancel creates no undo entry");
    doc.BeginEdit(); doc.FinishEdit();
    check(!doc.IsDirty(), "click without motion stays clean");
    Node* parent = doc.GetScene()->CreateChild("Transform test parent");
    parent->SetTransform(Vector3(3,4,-2), Quaternion(23,40,17), Vector3(2,3,4));
    node = parent->CreateChild("Transform test child");
    node->SetTransform(Vector3(1,2,3), Quaternion(10,20,30), Vector3(0.7f,1.2f,1.5f));
    const Vector3 localScale = node->GetScale();
    const Quaternion localRotation = node->GetRotation();
    const Vector3 target(8,-3,9);
    check(ApplyGizmoMatrix(node, Matrix3x4(target, node->GetWorldRotation(), node->GetWorldScale()).ToMatrix4(), TransformTool::Move), "parented move accepted");
    check(near(node->GetWorldPosition(), target), "rotated non-uniform parent world translation");
    check(node->GetRotation().Equals(localRotation) && near(node->GetScale(), localScale), "move preserves local rotation and scale");
    const Vector3 localPosition = node->GetPosition();
    const Quaternion worldRotation(45,65,-20);
    check(ApplyGizmoMatrix(node, Matrix3x4(node->GetWorldPosition(), worldRotation, node->GetWorldScale()).ToMatrix4(), TransformTool::Rotate), "parented rotation accepted");
    check(near(node->GetWorldRotation() * Vector3::FORWARD, worldRotation * Vector3::FORWARD) && near(node->GetWorldRotation() * Vector3::UP, worldRotation * Vector3::UP), "world rotation under rotated parent");
    check(near(node->GetPosition(), localPosition) && near(node->GetScale(), localScale), "rotate preserves position and scale");
    const Quaternion rotationBeforeScale = node->GetRotation();
    check(ApplyGizmoMatrix(node, Matrix3x4(node->GetWorldPosition(), node->GetWorldRotation(), Vector3(4,6,8)).ToMatrix4(), TransformTool::Scale), "parented scale accepted");
    check(near(node->GetWorldScale(), Vector3(4,6,8)), "non-uniform parent world scale");
    check(near(node->GetPosition(), localPosition) && node->GetRotation().Equals(rotationBeforeScale), "scale preserves position and rotation");
    const unsigned transformedId = node->GetID();
    const Vector3 transformedPosition = node->GetPosition();
    const Vector3 transformedScale = node->GetScale();
    const Quaternion transformedRotation = node->GetRotation();
    const String roundTrip = context->GetSubsystem<FileSystem>()->GetAppPreferencesDir("HellEngine", "Editor") +
        "gizmo-roundtrip-" + String(static_cast<int>(getpid())) + ".xml";
    check(doc.Save(roundTrip) && doc.Load(roundTrip), "parented transform save and reload");
    node = doc.GetScene()->GetNode(transformedId);
    check(node && near(node->GetPosition(), transformedPosition) && near(node->GetScale(), transformedScale) &&
        near(node->GetRotation() * Vector3::FORWARD, transformedRotation * Vector3::FORWARD) &&
        near(node->GetRotation() * Vector3::UP, transformedRotation * Vector3::UP), "parented local TRS survives file round trip");
    context->GetSubsystem<FileSystem>()->Delete(roundTrip);
    parent = node->GetParent();
    parent->SetScale(Vector3(0,1,1));
    check(!CanManipulate(node), "singular ancestor rejected");
    parent->SetScale(Vector3(-1,1,1));
    check(!CanManipulate(node), "mirrored ancestor explicitly rejected");
    parent->SetScale(Vector3::ONE);
    Matrix4 invalid = Matrix4::IDENTITY;
    invalid.m03_ = std::numeric_limits<float>::quiet_NaN();
    const Vector3 beforeInvalid = node->GetPosition();
    check(!ApplyGizmoMatrix(node, invalid, TransformTool::Move) && near(node->GetPosition(), beforeInvalid), "NaN transform rejected without mutation");
    check(!ApplyGizmoMatrix(node, Matrix3x4(Vector3::ZERO, Quaternion::IDENTITY, Vector3::ZERO).ToMatrix4(), TransformTool::Scale), "zero scale rejected");
    SharedPtr<Node> cameraNode(new Node(context));
    Camera* camera = cameraNode->CreateComponent<Camera>();
    cameraNode->SetPosition(Vector3(7,5,-9)); cameraNode->LookAt(Vector3::ZERO);
    camera->SetAspectRatio(1.6f);
    const Matrix4 vp = camera->GetProjection() * camera->GetView().ToMatrix4();
    const Vector3 testPoint(2,1,-1);
    const Vector4 clip = vp * Vector4(testPoint,1);
    const Vector2 screen = camera->WorldToScreenPoint(testPoint);
    check(Abs(screen.x_ - (clip.x_/clip.w_ + 1)*0.5f) < 0.0001f &&
        Abs(screen.y_ - (1 - clip.y_/clip.w_)*0.5f) < 0.0001f, "gizmo projection agrees with engine picking");
    const Matrix4 exported = ToGizmoMatrix(vp);
    check(Abs(exported.Data()[12] - vp.m03_) < 0.0001f, "translation exported in column-major slot");
    failures += RunGizmoInteractionChecks(camera, cameraNode);
    std::printf("HELL_GIZMO_TESTS: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
