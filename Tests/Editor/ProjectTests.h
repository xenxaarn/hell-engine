#pragma once
#include "../../Source/Editor/ProjectWorkspace.h"
#include "../../Source/Editor/SceneDocument.h"
#include <fstream>
#include <unistd.h>
#include <sys/stat.h>

inline int RunProjectChecks(Atomic::Context* context)
{
    using namespace Atomic; using namespace Hell;
    int checks=0,failures=0;
    auto check=[&](bool ok,const char* label) { ++checks; if (!ok) { ++failures; std::fprintf(stderr,"FAIL: %s\n",label); } };
    char pattern[]="/tmp/hell-project-XXXXXX"; char* folder=mkdtemp(pattern);
    check(folder!=nullptr,"temporary project directory"); if (!folder) return 1;
    const String root=folder; ProjectInfo project; String error;
    check(CreateProject(context,root,"Example",project,error),"create project");
    check(project.name=="Example" && project.resources==root+"/Resources" && project.scene.Empty(),"project fields");
    ProjectInfo read;
    check(ReadProject(context,project.file,read,error) && read.file==project.file,"project roundtrip");
    check(!CreateProject(context,root,"Overwrite",read,error),"nonempty project creation rejected");
    check(!CreateProject(context,root+"/missing","Name",read,error),"missing creation directory rejected");
    std::string detail;
    auto xml=[&](const std::string& data) { return SaveAsset(root.CString(),"Invalid.hell.xml",data,true,detail); };
    const String invalid=root+"/Invalid.hell.xml";
    check(xml("<hell-project version=\"2\" name=\"x\" resources=\"Resources\"/>"),"project fixture");
    check(!ReadProject(context,invalid,read,error),"unknown project version rejected");
    xml("<hell-project version=\"1\" name=\"x\" resources=\"../outside\"/>");
    check(!ReadProject(context,invalid,read,error),"resource traversal rejected");
    xml("<hell-project version=\"1\" name=\"x\" resources=\"/tmp\"/>");
    check(!ReadProject(context,invalid,read,error),"absolute resource path rejected");
    xml("<hell-project version=\"1\" name=\"x\" resources=\"Resources\" scene=\"../escape.xml\"/>");
    check(!ReadProject(context,invalid,read,error),"startup scene traversal rejected");
    xml("<hell-project version=\"1\" name=\"x\" resources=\"Resources\" scene=\"Missing.xml\"/>");
    check(!ReadProject(context,invalid,read,error),"missing startup scene rejected");
    symlink("/tmp",(root+"/Outside").CString());
    xml("<hell-project version=\"1\" name=\"x\" resources=\"Outside\"/>");
    check(!ReadProject(context,invalid,read,error),"escaping resource symlink rejected");
    unlink((root+"/Outside").CString());
    SceneDocument document(context); document.AddNode(true);
    const String scene=project.resources+"/Scene.xml";
    check(document.Save(scene) && !document.IsDirty(),"scene saved inside project");
    xml("<hell-project version=\"1\" name=\"Example\" resources=\"Resources\" scene=\"Scene.xml\"/>");
    check(ReadProject(context,invalid,read,error) && read.scene==scene,"project startup scene resolved");
    check(SetStartupScene(context,project,scene,error) && project.scene==scene,"set project startup scene");
    check(ReadProject(context,project.file,read,error) && read.scene==scene,"startup persisted to project config");
    check(!SetStartupScene(context,project,invalid,error),"startup outside resources rejected");
    SaveAsset(project.resources.CString(),"NotScene.xml","<material/>",false,detail);
    check(!SetStartupScene(context,project,project.resources+"/NotScene.xml",error),"material cannot become startup scene");
    mkfifo((project.resources+"/Pipe.xml").CString(),0600);
    check(!document.Load(project.resources+"/Pipe.xml"),"scene FIFO load rejected without blocking");
    check(!document.Save(project.resources+"/Pipe.xml"),"scene FIFO save rejected without blocking");
    check(!SetStartupScene(context,project,project.resources+"/Pipe.xml",error),"startup FIFO rejected without blocking");
    unlink((project.resources+"/Pipe.xml").CString());
    const std::string snapshot=document.Snapshot();
    check(!document.Load(invalid) && document.Snapshot()==snapshot,"loading project as scene preserves document");
    check(!document.Save(invalid),"scene save protects project XML");
    check(!document.Save(project.resources),"scene save rejects directory");
    check(!document.Save(root+"/Scene.txt"),"scene save requires XML extension");
    symlink(scene.CString(),(project.resources+"/Link.xml").CString());
    check(!document.Save(project.resources+"/Link.xml"),"scene save rejects destination symlink");
    unlink((project.resources+"/Link.xml").CString());
    check(document.Save(scene),"existing scene replacement");
    auto* cache=context->GetSubsystem<ResourceCache>(); cache->AddResourceDir(project.resources);
    SaveAsset(project.resources.CString(),"State.xml","<state value=\"red\"/>",false,detail);
    SharedPtr<XMLFile> oldState(cache->GetResource<XMLFile>("State.xml"));
    SharedPtr<XMLFile> core(cache->GetResource<XMLFile>("Techniques/NoTexture.xml"));
    check(oldState && oldState->GetRoot().GetAttribute("value")=="red","first project resource cached");
    unlink((project.resources+"/State.xml").CString());
    auto preserved=DetachProjectResources(context,project.resources);
    check(!cache->GetExistingResource<XMLFile>("State.xml") && oldState->GetRoot().GetAttribute("value")=="red","detach also removes deleted project files while preserving live references");
    check(cache->GetExistingResource<XMLFile>("Techniques/NoTexture.xml")==core,"detach preserves CoreData cache entries");
    cache->RemoveResourceDir(project.resources);
    mkdir((root+"/Other").CString(),0755); cache->AddResourceDir(root+"/Other");
    SaveAsset((root+"/Other").CString(),"State.xml","<state value=\"green\"/>",false,detail);
    SharedPtr<XMLFile> nextState(cache->GetResource<XMLFile>("State.xml"));
    check(nextState && nextState!=oldState && nextState->GetRoot().GetAttribute("value")=="green","same resource name loads from new project");
    DetachProjectResources(context,root+"/Other"); cache->RemoveResourceDir(root+"/Other"); cache->AddResourceDir(project.resources);
    for (const auto& resource:preserved) cache->AddManualResource(resource);
    check(cache->GetResource<XMLFile>("State.xml")==oldState,"failed switch can restore original cached resource identity");
    DetachProjectResources(context,project.resources); cache->RemoveResourceDir(project.resources);
    WorkspaceSession session; session.resources=project.resources;
    for (int i=0;i<12;++i) session.Remember(project.file,root+"/Scene"+String(i)+".xml");
    check(session.recentScenes.size()==8 && session.recentProjects.size()==1,"recent lists bounded and deduplicated");
    session.Remember(project.file,scene); session.Remember(project.file,scene);
    check(session.recentScenes.size()==8 && session.recentScenes.front()==scene,"most recent scene moved to front");
    const String state=root+"/Session.xml";
    check(session.Save(context,state),"session atomic write");
    WorkspaceSession loaded;
    check(loaded.Load(context,state) && loaded.scene==scene && loaded.project==project.file && loaded.resources==project.resources && loaded.recentScenes==session.recentScenes,"session roundtrip");
    check(session.Save(context,state),"session replacement");
    SaveAsset(root.CString(),"Session.xml","<broken",true,detail);
    check(!loaded.Load(context,state) && loaded.scene==scene,"malformed session preserves state");
    SaveAsset(root.CString(),"Session.xml","<hell-workspace version=\"1\" scene=\"relative.xml\"/>",true,detail);
    check(!loaded.Load(context,state),"relative session scene rejected");
    SaveAsset(root.CString(),"Session.xml",std::string(65537,'x'),true,detail);
    check(!loaded.Load(context,state),"oversized session rejected");
    SaveAsset(root.CString(),"Invalid.hell.xml",std::string(65537,'x'),true,detail);
    check(!ReadProject(context,invalid,read,error),"oversized project rejected");
    check(!ReadProject(context,scene,read,error),"scene XML is not a project");
    symlink(project.file.CString(),(root+"/Alias.xml").CString());
    check(!ReadProject(context,root+"/Alias.xml",read,error),"project file symlink rejected");
    unlink((root+"/Alias.xml").CString());
    context->GetSubsystem<FileSystem>()->RemoveDir(root,true);
    std::printf("HELL_PROJECT_TESTS: %d checks, %d failures\n",checks,failures);
    return failures ? 1 : 0;
}
