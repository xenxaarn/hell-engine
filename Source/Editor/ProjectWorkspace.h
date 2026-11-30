#pragma once
#include <Atomic/Core/Context.h>
#include <Atomic/Container/Str.h>
#include <vector>
#include <Atomic/Resource/Resource.h>

namespace Hell
{
std::vector<Atomic::SharedPtr<Atomic::Resource>> DetachProjectResources(Atomic::Context* context, const Atomic::String& root);
struct ProjectInfo
{
    Atomic::String file, name, resources, scene;
};
bool ReadProject(Atomic::Context* context, const Atomic::String& file, ProjectInfo& project, Atomic::String& error);
bool SetStartupScene(Atomic::Context* context, ProjectInfo& project, const Atomic::String& scene, Atomic::String& error);
bool CreateProject(Atomic::Context* context, const Atomic::String& directory, const Atomic::String& name, ProjectInfo& project, Atomic::String& error);
struct WorkspaceSession
{
    Atomic::String project, scene, resources;
    std::vector<Atomic::String> recentProjects, recentScenes;
    void Remember(const Atomic::String& projectFile, const Atomic::String& sceneFile);
    bool Load(Atomic::Context* context, const Atomic::String& file);
    bool Save(Atomic::Context* context, const Atomic::String& file) const;
};
}
