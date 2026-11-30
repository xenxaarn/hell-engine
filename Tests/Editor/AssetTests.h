#pragma once
#include "../../Source/Editor/AssetPipeline.h"
#include "../../Source/Editor/SceneDocument.h"
#include <Atomic/Graphics/StaticModel.h>
#include <Atomic/Graphics/Geometry.h>
#include <limits>
#include <fstream>
#include <unistd.h>
#include <sys/stat.h>

inline int RunAssetChecks(Atomic::Context* context)
{
    using namespace Atomic; using namespace Hell;
    int failures=0, checks=0;
    const auto check=[&](bool ok,const char* label) { ++checks; if (!ok) { ++failures; std::fprintf(stderr,"FAIL: %s\n",label); } };
    const std::string triangle="v 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nvt 1 0\nvt 0 1\nvn 0 0 1\nf 1/1/1 2/2/1 3/3/1\n";
    ImportSettings settings; MeshData mesh; std::string error;
    check(ParseOBJ(triangle,settings,mesh,error) && mesh.triangles==1 && mesh.vertices.size()==3,"triangle and full corner attributes");
    check(mesh.bounds.max_==Vector3(1,1,0) && mesh.vertices[0].uv==Vector2(0,1),"bounds and UV V reflection");
    check(mesh.vertices[0].normal==Vector3(0,0,1),"explicit normals preserved");
    check((mesh.vertices[1].position-mesh.vertices[0].position).CrossProduct(mesh.vertices[2].position-mesh.vertices[0].position).DotProduct(mesh.vertices[0].normal)>0,"front face winding agrees with supplied normals");
    check(ParseOBJ("v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nf -4 -3 -2 -1\n",settings,mesh,error) && mesh.triangles==2,"convex quad and negative indices");
    check(!ParseOBJ("v 0 0 0\nf 1 2 3\n",settings,mesh,error) && error.find("line 2")!=std::string::npos,"out of range face reports line");
    check(!ParseOBJ("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 0 2 3\n",settings,mesh,error),"zero index rejected");
    check(!ParseOBJ("v nan 0 0\n",settings,mesh,error),"nonfinite position rejected");
    check(!ParseOBJ("v 0 0 0\nv 1 0 0\nv 2 0 0\nf 1 2 3\n",settings,mesh,error),"degenerate triangle rejected");
    check(!ParseOBJ("v 0 0 0\nv 2 0 0\nv 1 0.5 0\nv 2 2 0\nv 0 2 0\nf 1 2 3 4 5\n",settings,mesh,error),"concave polygon rejected explicitly");
    check(!ParseOBJ("v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 1\nf 1 2 3 4\n",settings,mesh,error),"nonplanar polygon rejected");
    check(!ParseOBJ("curv 1 2 3\n",settings,mesh,error),"unsupported freeform geometry rejected");
    check(ParseOBJ(triangle+"mtllib ignored.mtl\nusemtl test\ns 1\n",settings,mesh,error) && mesh.warnings.find("not imported")!=std::string::npos,"material and smoothing warnings");
    settings.scale=2; settings.flipZ=true; settings.flipV=false; settings.recalculateNormals=true;
    check(ParseOBJ(triangle,settings,mesh,error) && mesh.bounds.max_==Vector3(2,2,0) && mesh.vertices[0].normal==Vector3(0,0,-1),"scale reflection and regenerated normals");
    ImportSettings smallSettings; smallSettings.scale=0.0001f;
    check(ParseOBJ(triangle,smallSettings,mesh,error),"minimum supported import scale accepts a unit triangle");
    ImportSettings invalidSettings; invalidSettings.scale=-1;
    check(!ParseOBJ(triangle,invalidSettings,mesh,error),"negative import scale rejected");
    check(!ParseOBJ("# empty mesh\n",settings,mesh,error),"empty mesh rejected");
    check(!ParseOBJ("v 0 0 0\nv 1 0 0\nv 0 1 0\nvn 0 0 0\nf 1 2 3\n",settings,mesh,error),"zero normal rejected");
    check(!ValidResourceName("../escape.mdl") && !ValidResourceName("/tmp/x") && !ValidResourceName("Models//x") && !ValidResourceName("Models/./x"),"unsafe resource names rejected");
    check(ValidResourceName("Models/Hello World.mdl"),"normal relative resource name accepted");
    char pattern[]="/tmp/hell-assets-XXXXXX"; char* directory=mkdtemp(pattern);
    check(directory!=nullptr,"temporary resource fixture"); if (!directory) return 1;
    const std::string root=directory; auto* cache=context->GetSubsystem<ResourceCache>(); cache->AddResourceDir(root.c_str());
    check(SaveAsset(root,"source.obj",triangle,false,error),"safe source fixture write");
    check(ImportOBJ(context,root,root+"/source.obj","Models/Triangle.mdl",settings,error),"OBJ import publishes native model and settings");
    Model* model=cache->GetResource<Model>("Models/Triangle.mdl");
    check(model && model->GetNumGeometries()==1 && model->GetBoundingBox().max_==Vector3(2,2,0),"native model reload preserves bounds and geometry");
    check(model && model->GetGeometry(0,0) && model->GetGeometry(0,0)->GetIndexCount()==3,"serialized native geometry has three indices");
    ImportSettings restored; std::string source,output;
    check(ReadImportSettings(root+"/Models/Triangle.mdl.import.xml",restored,source,output,error) && restored.scale==2 && restored.flipZ && !restored.flipV && restored.recalculateNormals && output=="Models/Triangle.mdl","import settings round trip");
    check(!ImportOBJ(context,root,root+"/source.obj","Models/Triangle.mdl",settings,error),"existing model protected");
    check(!ImportOBJ(context,root,root+"/source.obj","../escape.mdl",settings,error),"import traversal rejected");
    check(symlink("/tmp",(root+"/Outside").c_str())==0 && !SaveAsset(root,"Outside/hell-must-not-write",triangle,false,error),"symlink directory escape blocked");
    check(symlink("/tmp/hell-asset-no-target",(root+"/link.xml").c_str())==0 && !SaveAsset(root,"link.xml",triangle,true,error),"symlink target overwrite blocked");
    check(symlink("/tmp/hell-asset-no-target",(root+"/Models/Rollback.mdl.import.xml").c_str())==0,"sidecar failure fixture");
    check(!ImportOBJ(context,root,root+"/source.obj","Models/Rollback.mdl",settings,error) && access((root+"/Models/Rollback.mdl").c_str(),F_OK)!=0,"failed sidecar publication rolls back model");
    Material* original=cache->GetResource<Material>("Materials/DefaultGrey.xml"); auto staged=original->Clone();
    const Variant originalColor=original->GetShaderParameter("MatDiffColor"); staged->SetShaderParameter("MatDiffColor",Vector4(.2f,.4f,.6f,1));
    check(original->GetShaderParameter("MatDiffColor")==originalColor,"material edits are isolated from resource cache");
    check(SaveMaterial(context,root,"Materials/Test.xml",staged,false,error),"save staged project material");
    auto* saved=cache->GetResource<Material>("Materials/Test.xml");
    XMLFile materialXML(context); File materialFile(context,(root+"/Materials/Test.xml").c_str(),FILE_READ);
    check(materialXML.Load(materialFile) && saved && saved->Load(materialXML.GetRoot()),"explicit material XML load in headless mode");
    check(saved && saved->GetShaderParameter("MatDiffColor").GetVector4().Equals(Vector4(.2f,.4f,.6f,1)),"material color round trip");
    staged->SetShaderParameter("MatDiffColor",Vector4(.8f,.1f,.3f,1));
    check(!SaveMaterial(context,root,"Materials/Test.xml",staged,false,error),"material replacement requires permission");
    check(SaveMaterial(context,root,"Materials/Test.xml",staged,true,error),"material replacement accepted explicitly");
    File replacedFile(context,(root+"/Materials/Test.xml").c_str(),FILE_READ); XMLFile replacedXML(context);
    check(replacedXML.Load(replacedFile) && saved->Load(replacedXML.GetRoot()) && saved->GetShaderParameter("MatDiffColor").GetVector4().Equals(Vector4(.8f,.1f,.3f,1)),"replaced material XML preserves edited color");
    check(!SaveMaterial(context,root,"Materials/DefaultGrey.xml",staged,true,error),"CoreData overwrite and shadow blocked");
    SaveAsset(root,"Scenes/NotMaterial.xml","<scene />",false,error);
    check(!SaveMaterial(context,root,"Scenes/NotMaterial.xml",staged,true,error),"material save cannot overwrite scene XML");
    staged->SetShaderParameter("MatDiffColor",Vector4(std::numeric_limits<float>::quiet_NaN(),0,0,1));
    check(!SaveMaterial(context,root,"Materials/Invalid.xml",staged,false,error),"NaN material values rejected");
    SceneDocument doc(context); doc.BeginEdit(); auto* node=doc.GetScene()->CreateChild("Imported mesh"); const unsigned id=node->GetID();
    node->CreateComponent<StaticModel>()->SetModel(model); doc.FinishEdit();
    check(doc.Undo() && !doc.GetScene()->GetNode(id),"model placement undo");
    check(doc.Redo() && doc.GetScene()->GetNode(id)->GetComponent<StaticModel>()->GetModel()==model,"model placement redo and XML resource resolution");
    unlink((root+"/Outside").c_str()); unlink((root+"/link.xml").c_str()); unlink((root+"/Models/Rollback.mdl.import.xml").c_str());
    cache->RemoveResourceDir(root.c_str());
    check(context->GetSubsystem<FileSystem>()->RemoveDir(root.c_str(),true) && access(root.c_str(),F_OK)!=0,"Linux directory cleanup terminates and removes fixture");
    std::printf("HELL_ASSET_TESTS: %d checks, %d failures\n",checks,failures); return failures ? 1 : 0;
}
