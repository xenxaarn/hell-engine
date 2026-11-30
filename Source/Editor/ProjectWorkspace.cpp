#include "ProjectWorkspace.h"
#include "AssetPipeline.h"
#include <Atomic/IO/File.h>
#include <Atomic/IO/FileSystem.h>
#include <Atomic/IO/VectorBuffer.h>
#include <Atomic/Resource/XMLFile.h>
#include <Atomic/Resource/ResourceCache.h>
#include <algorithm>
#include <cstdlib>
#include <sys/stat.h>
#include <unistd.h>

namespace Hell
{
using namespace Atomic;
namespace
{
String Canonical(const String& path)
{
    char* resolved=realpath(path.CString(),nullptr);
    String result=resolved ? resolved : ""; free(resolved); return result;
}
bool LoadXML(Context* context,const String& file,XMLFile& xml,const char* root)
{
    struct stat info;
    if (lstat(file.CString(),&info) || !S_ISREG(info.st_mode) || info.st_size<=0 || info.st_size>65536) return false;
    File input(context,file,FILE_READ);
    return input.IsOpen() && xml.Load(input) && xml.GetRoot().GetName()==root;
}
std::string XMLBytes(XMLFile& xml)
{
    VectorBuffer buffer; if (!xml.Save(buffer)) return {};
    return std::string(reinterpret_cast<const char*>(buffer.GetData()),buffer.GetSize());
}
void Recent(std::vector<String>& list,const String& value)
{
    if (value.Empty()) return;
    list.erase(std::remove(list.begin(),list.end(),value),list.end());
    list.insert(list.begin(),value); if (list.size()>8) list.resize(8);
}
}
std::vector<SharedPtr<Resource>> DetachProjectResources(Context* context,const String& root)
{
    std::vector<SharedPtr<Resource>> resources;
    auto* cache=context->GetSubsystem<ResourceCache>();
    if (root.Empty()) return resources;
    const String prefix=AddTrailingSlash(root);
    for (const auto& group:cache->GetAllResources())
        for (const auto& entry:group.second_.resources_)
        {
            const String source=Canonical(cache->GetResourceFileName(entry.second_->GetName()));
            if (source.StartsWith(prefix) || source.Empty()) resources.push_back(entry.second_);
        }
    for (const auto& resource:resources) cache->ReleaseResource(resource->GetType(),resource->GetName(),true);
    return resources;
}
bool ReadProject(Context* context,const String& file,ProjectInfo& project,String& error)
{
    XMLFile xml(context);
    if (!LoadXML(context,file,xml,"hell-project")) { error="Project must be a regular XML file smaller than 64 KiB."; return false; }
    XMLElement root=xml.GetRoot(); const String folder=GetPath(Canonical(file));
    const String resources=root.GetAttribute("resources"),scene=root.GetAttribute("scene"),name=root.GetAttribute("name");
    if (root.GetInt("version")!=1 || name.Trimmed().Empty() || name.Length()>128 ||
        !ValidResourceName(resources.CString()) || (!scene.Empty() && (!ValidResourceName(scene.CString()) || GetExtension(scene)!=".xml")))
    { error="Invalid project version, name, resource path, or scene path."; return false; }
    const String resourcePath=Canonical(folder+resources);
    if (folder.Empty() || file.Length()>=1024 || resourcePath.Length()>=768 || resourcePath.Empty() || !resourcePath.StartsWith(folder) || !context->GetSubsystem<FileSystem>()->DirExists(resourcePath))
    { error="Project resources must be an existing directory inside the project."; return false; }
    if (!scene.Empty())
    {
        const String resolved=Canonical(AddTrailingSlash(resourcePath)+scene);
        if (resolved.Empty() || resolved.Length()>=1024 || !resolved.StartsWith(AddTrailingSlash(resourcePath)) || !context->GetSubsystem<FileSystem>()->FileExists(resolved))
        { error="Project startup scene is missing or outside its resource directory."; return false; }
    }
    ProjectInfo candidate; candidate.file=Canonical(file); candidate.name=name; candidate.resources=resourcePath;
    candidate.scene=scene.Empty() ? String::EMPTY : AddTrailingSlash(resourcePath)+scene;
    project=candidate; error.Clear(); return true;
}
bool CreateProject(Context* context,const String& directory,const String& name,ProjectInfo& project,String& error)
{
    const String folder=Canonical(directory);
    if (folder.Empty() || name.Trimmed().Empty() || name.Length()>128) { error="Choose an existing empty directory and a name of 1 to 128 characters."; return false; }
    Vector<String> entries;
    context->GetSubsystem<FileSystem>()->ScanDir(entries,folder,"*",SCAN_FILES|SCAN_DIRS|SCAN_HIDDEN,false);
    for (const auto& entry:entries) if (entry!="." && entry!="..") { error="New projects require an empty directory; existing content was preserved."; return false; }
    if (mkdir((AddTrailingSlash(folder)+"Resources").CString(),0755)) { error="Could not create project Resources directory."; return false; }
    XMLFile xml(context); XMLElement root=xml.CreateRoot("hell-project"); root.SetInt("version",1);
    root.SetAttribute("name",name.Trimmed()); root.SetAttribute("resources","Resources");
    std::string detail;
    if (!SaveAsset(folder.CString(),"Project.hell.xml",XMLBytes(xml),false,detail))
    { rmdir((AddTrailingSlash(folder)+"Resources").CString()); error=detail.c_str(); return false; }
    return ReadProject(context,AddTrailingSlash(folder)+"Project.hell.xml",project,error);
}
bool SetStartupScene(Context* context,ProjectInfo& project,const String& scene,String& error)
{
    ProjectInfo current;
    if (!ReadProject(context,project.file,current,error)) return false;
    const String canonical=Canonical(scene), prefix=AddTrailingSlash(current.resources);
    if (canonical.Empty() || !canonical.StartsWith(prefix) || GetExtension(canonical)!=".xml")
    { error="Save a scene inside project resources before making it the startup scene."; return false; }
    struct stat info;
    if (lstat(canonical.CString(),&info) || !S_ISREG(info.st_mode)) { error="Startup scene must be a regular file."; return false; }
    XMLFile sceneXML(context); File input(context,canonical,FILE_READ);
    if (!input.IsOpen() || input.GetSize()>32*1024*1024 || !sceneXML.Load(input) || sceneXML.GetRoot().GetName()!="scene")
    { error="Startup file must be a saved scene XML."; return false; }
    XMLFile xml(context); if (!LoadXML(context,project.file,xml,"hell-project")) return false;
    xml.GetRoot().SetAttribute("scene",canonical.Substring(prefix.Length()));
    std::string detail;
    if (!SaveAsset(GetPath(project.file).CString(),GetFileNameAndExtension(project.file).CString(),XMLBytes(xml),true,detail))
    { error=detail.c_str(); return false; }
    current.scene=canonical; project=current; error.Clear(); return true;
}
void WorkspaceSession::Remember(const String& projectFile,const String& sceneFile)
{
    project=projectFile; scene=sceneFile; Recent(recentProjects,projectFile); Recent(recentScenes,sceneFile);
}
bool WorkspaceSession::Load(Context* context,const String& file)
{
    XMLFile xml(context); if (!LoadXML(context,file,xml,"hell-workspace") || xml.GetRoot().GetInt("version")!=1) return false;
    WorkspaceSession candidate; auto root=xml.GetRoot(); candidate.project=root.GetAttribute("project"); candidate.scene=root.GetAttribute("scene"); candidate.resources=root.GetAttribute("resources");
    auto read=[&](const char* tag,std::vector<String>& list)
    {
        for (auto child=root.GetChild(tag); child && list.size()<8; child=child.GetNext(tag))
        {
            const String path=child.GetAttribute("path");
            if (path.StartsWith("/") && path.Length()<1024 && std::find(list.begin(),list.end(),path)==list.end()) list.push_back(path);
        }
    };
    if ((!candidate.project.Empty() && (!candidate.project.StartsWith("/") || candidate.project.Length()>=1024)) ||
        (!candidate.scene.Empty() && (!candidate.scene.StartsWith("/") || candidate.scene.Length()>=1024))) return false;
    if (!candidate.resources.Empty() && (!candidate.resources.StartsWith("/") || candidate.resources.Length()>=1024)) return false;
    read("project",candidate.recentProjects); read("scene",candidate.recentScenes); *this=candidate; return true;
}
bool WorkspaceSession::Save(Context* context,const String& file) const
{
    XMLFile xml(context); auto root=xml.CreateRoot("hell-workspace"); root.SetInt("version",1); root.SetAttribute("project",project); root.SetAttribute("scene",scene); root.SetAttribute("resources",resources);
    for (const auto& value:recentProjects) root.CreateChild("project").SetAttribute("path",value);
    for (const auto& value:recentScenes) root.CreateChild("scene").SetAttribute("path",value);
    std::string error; return SaveAsset(GetPath(file).CString(),GetFileNameAndExtension(file).CString(),XMLBytes(xml),true,error);
}
}
