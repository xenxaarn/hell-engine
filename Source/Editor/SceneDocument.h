#pragma once
#include <Atomic/Core/Context.h>
#include <Atomic/Graphics/CustomGeometry.h>
#include <Atomic/Graphics/Light.h>
#include <Atomic/Graphics/Material.h>
#include <Atomic/Graphics/Octree.h>
#include <Atomic/Graphics/Zone.h>
#include <Atomic/IO/File.h>
#include <Atomic/IO/FileSystem.h>
#include <Atomic/IO/VectorBuffer.h>
#include <Atomic/Resource/ResourceCache.h>
#include <Atomic/Resource/XMLFile.h>
#include <Atomic/Scene/Scene.h>
#include <string>
#include <vector>
#include "AssetPipeline.h"
#include <sys/stat.h>
#include <Atomic/Graphics/StaticModel.h>
#include <cmath>

namespace Hell
{
using namespace Atomic;

static void AddBoxGeometry(Node* node, ResourceCache* cache)
{
    const Vector3 corners[] = {
        {-0.5f,-0.5f,-0.5f}, {0.5f,-0.5f,-0.5f}, {0.5f,0.5f,-0.5f}, {-0.5f,0.5f,-0.5f},
        {-0.5f,-0.5f,0.5f}, {0.5f,-0.5f,0.5f}, {0.5f,0.5f,0.5f}, {-0.5f,0.5f,0.5f}
    };
    const unsigned faces[][4] = {{0,3,2,1},{5,6,7,4},{4,7,3,0},{1,2,6,5},{3,7,6,2},{4,0,1,5}};
    const Vector3 normals[] = {{0,0,-1},{0,0,1},{-1,0,0},{1,0,0},{0,1,0},{0,-1,0}};
    const unsigned triangles[] = {0,1,2,0,2,3};
    CustomGeometry* geometry = node->CreateComponent<CustomGeometry>();
    geometry->BeginGeometry(0, TRIANGLE_LIST);
    for (unsigned face = 0; face < 6; ++face)
        for (unsigned vertex : triangles)
        {
            geometry->DefineVertex(corners[faces[face][vertex]]);
            geometry->DefineNormal(normals[face]);
        }
    geometry->Commit();
    geometry->SetMaterial(cache->GetResource<Material>("Materials/DefaultGrey.xml"));
}

class SceneDocument
{
public:
    explicit SceneDocument(Context* context) : context_(context) { New(); }

    Scene* GetScene() const { return scene_; }
    Node* GetSelection() const { return scene_->GetNode(selection_); }
    void Select(unsigned id) { FinishEdit(); selection_ = id; }
    bool IsDirty() const { return dirty_; }
    const String& Error() const { return error_; }

    void New()
    {
        scene_ = new Scene(context_);
        scene_->SetUpdateEnabled(false);
        scene_->CreateComponent<Octree>();
        Zone* zone = scene_->CreateComponent<Zone>();
        zone->SetBoundingBox(BoundingBox(-1000.0f, 1000.0f));
        zone->SetAmbientColor(Color(0.3f, 0.32f, 0.38f));
        zone->SetFogColor(Color(0.075f, 0.09f, 0.12f));
        zone->SetFogStart(100.0f);
        zone->SetFogEnd(300.0f);
        Node* light = scene_->CreateChild("Directional Light");
        light->SetDirection(Vector3(0.5f, -1.0f, 0.6f));
        light->CreateComponent<Light>()->SetLightType(LIGHT_DIRECTIONAL);
        Node* ground = scene_->CreateChild("Ground");
        ground->SetPosition(Vector3(0, -0.65f, 0));
        ground->SetScale(Vector3(12, 0.25f, 12));
        AddBoxGeometry(ground, context_->GetSubsystem<ResourceCache>());
        Node* box = scene_->CreateChild("Cube");
        AddBoxGeometry(box, context_->GetSubsystem<ResourceCache>());
        selection_ = box->GetID();
        undo_.clear();
        redo_.clear();
        pending_.clear();
        dirty_ = false;
        error_.Clear();
    }

    std::string Snapshot() const
    {
        VectorBuffer buffer;
        if (!scene_->SaveXML(buffer))
            return {};
        return std::string(reinterpret_cast<const char*>(buffer.GetData()), buffer.GetSize());
    }

    bool Restore(const std::string& snapshot)
    {
        SharedPtr<Scene> candidate(new Scene(context_));
        XMLFile xml(context_);
        if (!xml.FromString(snapshot.c_str()) || xml.GetRoot().GetName() != "scene" || !candidate->LoadXML(xml.GetRoot()))
        {
            error_ = "Invalid scene XML; current scene was preserved.";
            return false;
        }
        candidate->SetUpdateEnabled(false);
        if (!candidate->GetComponent<Octree>())
            candidate->CreateComponent<Octree>();
        scene_ = candidate;
        if (!GetSelection())
            selection_ = 0;
        error_.Clear();
        return true;
    }

    void BeginEdit()
    {
        if (pending_.empty())
        {
            pending_ = Snapshot();
            pendingDirty_ = dirty_;
        }
        dirty_ = true;
    }

    void FinishEdit()
    {
        if (pending_.empty())
            return;
        if (pending_ != Snapshot())
        {
            undo_.push_back(pending_);
            if (undo_.size() > 64)
                undo_.erase(undo_.begin());
            redo_.clear();
        }
        else
            dirty_ = pendingDirty_;
        pending_.clear();
    }

    bool CancelEdit()
    {
        if (pending_.empty()) return false;
        const bool restored = Restore(pending_);
        if (restored)
        {
            dirty_ = pendingDirty_;
            pending_.clear();
        }
        return restored;
    }

    Node* AddNode(bool cube, const String& componentType=String::EMPTY)
    {
        FinishEdit();
        BeginEdit();
        Node* node = scene_->CreateChild(cube ? "Cube" : componentType.Empty() ? "Node" : componentType);
        if (cube) AddBoxGeometry(node, context_->GetSubsystem<ResourceCache>());
        if (!componentType.Empty() && !node->CreateComponent(StringHash(componentType)))
        { CancelEdit(); error_="Component is not registered in this build."; return nullptr; }
        selection_ = node->GetID();
        FinishEdit();
        return node;
    }

    Node* DuplicateSelection()
    {
        Node* source = GetSelection();
        if (!source || source == scene_.Get())
            return nullptr;
        FinishEdit();
        BeginEdit();
        Node* copy = source->Clone();
        if (copy)
        {
            copy->SetName(source->GetName() + " Copy");
            selection_ = copy->GetID();
        }
        FinishEdit();
        return copy;
    }

    bool Reparent(unsigned childID,unsigned parentID)
    {
        Node* child=scene_->GetNode(childID); Node* parent=scene_->GetNode(parentID);
        if (!child || !parent || child==scene_ || child==parent || child->GetParent()==parent) return false;
        for (Node* ancestor=parent;ancestor;ancestor=ancestor->GetParent()) if (ancestor==child) return false;
        for (Node* node:{child,parent})
            for (Node* ancestor=node;ancestor;ancestor=ancestor->GetParent())
            {
                const Vector3 scale=ancestor->GetScale();
                if (!std::isfinite(scale.x_) || !std::isfinite(scale.y_) || !std::isfinite(scale.z_) ||
                    scale.x_<=0.00001f || scale.y_<=0.00001f || scale.z_<=0.00001f) return false;
            }
        FinishEdit(); BeginEdit();
        const Vector3 position=child->GetWorldPosition(),scale=child->GetWorldScale();
        const Quaternion rotation=child->GetWorldRotation();
        child->SetParent(parent); child->SetWorldTransform(position,rotation,scale);
        selection_=childID; FinishEdit(); return true;
    }

    Node* AddModel(const String& resource,const Vector3& position=Vector3::ZERO)
    {
        Model* model=context_->GetSubsystem<ResourceCache>()->GetResource<Model>(resource);
        if (!model) return nullptr;
        FinishEdit(); BeginEdit();
        Node* node=scene_->CreateChild(GetFileName(resource)); node->SetPosition(position);
        auto* object=node->CreateComponent<StaticModel>(); object->SetModel(model);
        object->SetMaterial(context_->GetSubsystem<ResourceCache>()->GetResource<Material>("Materials/DefaultGrey.xml"));
        selection_=node->GetID(); FinishEdit(); return node;
    }

    Component* AddComponent(const String& type)
    {
        Node* node = GetSelection();
        if (!node || node->GetComponent(StringHash(type)))
            return nullptr;
        FinishEdit();
        BeginEdit();
        Component* component = node->CreateComponent(StringHash(type));
        if (!component)
            error_ = "Component is not registered in this build.";
        FinishEdit();
        return component;
    }

    void RemoveComponent(Component* component)
    {
        Node* node = GetSelection();
        if (!node || !component || component->GetNode() != node || component->GetTypeName() == "Octree")
            return;
        FinishEdit();
        BeginEdit();
        node->RemoveComponent(component);
        FinishEdit();
    }

    void DeleteSelection()
    {
        Node* node = GetSelection();
        if (!node || node == scene_.Get())
            return;
        FinishEdit();
        BeginEdit();
        node->Remove();
        selection_ = 0;
        FinishEdit();
    }

    bool Undo()
    {
        FinishEdit();
        if (undo_.empty())
            return false;
        const std::string current = Snapshot();
        if (!Restore(undo_.back()))
            return false;
        redo_.push_back(current);
        undo_.pop_back();
        dirty_ = true;
        return true;
    }

    bool Redo()
    {
        FinishEdit();
        if (redo_.empty())
            return false;
        const std::string current = Snapshot();
        if (!Restore(redo_.back()))
            return false;
        undo_.push_back(current);
        redo_.pop_back();
        dirty_ = true;
        return true;
    }

    bool Save(const String& path)
    {
        FinishEdit();
        struct stat info;
        if (path.Empty() || GetExtension(path)!=".xml") { error_="Choose a scene XML path."; return false; }
        if (lstat(path.CString(),&info)==0)
        {
            if (!S_ISREG(info.st_mode) || info.st_size>32*1024*1024)
            { error_="Scene destination must be a regular scene XML file."; return false; }
            File input(context_,path,FILE_READ); XMLFile xml(context_);
            if (!input.IsOpen() || !xml.Load(input) || xml.GetRoot().GetName()!="scene")
            { error_="Destination is not a scene XML file; nothing was overwritten."; return false; }
        }
        const std::string bytes=Snapshot(); std::string detail;
        if (bytes.empty() || bytes.size()>32*1024*1024 ||
            !SaveAsset(GetPath(path).Empty() ? "." : GetPath(path).CString(),GetFileNameAndExtension(path).CString(),bytes,true,detail))
        { error_=detail.empty() ? "Scene is empty or larger than 32 MiB." : detail.c_str(); return false; }
        dirty_ = false;
        error_.Clear();
        return true;
    }

    bool Load(const String& path)
    {
        FinishEdit();
        struct stat info;
        if (lstat(path.CString(),&info) || !S_ISREG(info.st_mode) || info.st_size<=0 || info.st_size>32*1024*1024)
        { error_="Choose a regular scene XML file no larger than 32 MiB."; return false; }
        File file(context_, path, FILE_READ);
        if (!file.IsOpen() || !file.GetSize() || file.GetSize() > 32 * 1024 * 1024)
        {
            error_ = "Scene missing, unreadable, or larger than 32 MiB.";
            return false;
        }
        std::string data(file.GetSize(), '\0');
        if (file.Read(&data[0], static_cast<unsigned>(data.size())) != data.size() || !Restore(data))
        {
            error_ = "Could not load scene; current scene was preserved.";
            return false;
        }
        selection_ = 0;
        undo_.clear();
        redo_.clear();
        dirty_ = false;
        return true;
    }

private:
    Context* context_;
    SharedPtr<Scene> scene_;
    unsigned selection_ = 0;
    bool dirty_ = false;
    bool pendingDirty_ = false;
    String error_;
    std::string pending_;
    std::vector<std::string> undo_;
    std::vector<std::string> redo_;
};

}
