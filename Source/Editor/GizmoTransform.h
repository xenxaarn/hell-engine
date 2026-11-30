#pragma once
#include <Atomic/Scene/Node.h>
#include <Atomic/Math/Matrix4.h>
#include <cmath>

namespace Hell
{
using namespace Atomic;
enum class TransformTool { Select, Move, Rotate, Scale };

inline Matrix4 GizmoMatrix(const float* columnMajor)
{
    return Matrix4(columnMajor).Transpose();
}

inline Matrix4 ToGizmoMatrix(const Matrix4& matrix) { return matrix.Transpose(); }

inline bool CanManipulate(Node* node)
{
    for (Node* current = node; current; current = current->GetParent())
    {
        const Matrix3x4 transform = current->GetTransform();
        for (unsigned i = 0; i < 12; ++i)
            if (!std::isfinite(transform.Data()[i])) return false;
        const Vector3 scale = current->GetScale();
        if (!(scale.x_ > 0.0001f && scale.y_ > 0.0001f && scale.z_ > 0.0001f)) return false;
    }
    return node != nullptr;
}

inline Matrix4 GizmoModel(Node* node)
{
    // Engine nodes store TRS, not shear. Use the engine's world TRS semantics.
    return Matrix3x4(node->GetWorldPosition(), node->GetWorldRotation(), node->GetWorldScale()).ToMatrix4();
}

inline bool ApplyGizmoMatrix(Node* node, const Matrix4& world, TransformTool tool)
{
    if (!CanManipulate(node)) return false;
    for (unsigned i = 0; i < 16; ++i)
        if (!std::isfinite(world.Data()[i])) return false;
    Vector3 position, scale;
    Quaternion rotation;
    Matrix3x4(world).Decompose(position, rotation, scale);
    if (!(scale.x_ > 0.0001f && scale.y_ > 0.0001f && scale.z_ > 0.0001f)) return false;
    if (tool == TransformTool::Move) node->SetWorldPosition(position);
    else if (tool == TransformTool::Rotate) node->SetWorldRotation(rotation.Normalized());
    else if (tool == TransformTool::Scale)
        node->SetScale(node->GetScale() * (scale / node->GetWorldScale()));
    else return false;
    return true;
}
}
