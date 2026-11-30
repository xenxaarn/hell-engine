#pragma once
#include "../../Source/Editor/SceneDocument.h"
#include <Atomic/Graphics/Camera.h>
#include <Atomic/Graphics/StaticModel.h>
#include <unistd.h>

inline int RunAuthoringChecks(Atomic::Context* context)
{
    using namespace Atomic; using namespace Hell;
    int checks=0,failures=0;
    auto check=[&](bool ok,const char* label) { ++checks; if (!ok) { ++failures; std::fprintf(stderr,"FAIL: %s\n",label); } };
    SceneDocument doc(context);
    const std::string initial=doc.Snapshot();
    Node* light=doc.AddNode(false,"Light"); const unsigned lightID=light ? light->GetID() : 0;
    check(light && light->GetComponent<Light>() && light->GetName()=="Light","core light creation");
    check(doc.Undo() && !doc.GetScene()->GetNode(lightID) && doc.Snapshot()==initial,"create object and component is one undo transaction");
    check(doc.Redo() && doc.GetScene()->GetNode(lightID)->GetComponent<Light>(),"component creation redo");
    const std::string beforeInvalid=doc.Snapshot();
    check(!doc.AddNode(false,"NotARegisteredComponent") && doc.Snapshot()==beforeInvalid,"failed component creation rolls back node");
    Node* camera=doc.AddNode(false,"Camera"); check(camera && camera->GetComponent<Camera>(),"core camera creation");
    Node* parent=doc.AddNode(false); const unsigned parentID=parent->GetID();
    Node* child=doc.AddNode(true); const unsigned childID=child->GetID();
    doc.BeginEdit(); parent->SetTransform(Vector3(3,1,2),Quaternion(0,35,0),Vector3(2,2,2)); child->SetPosition(Vector3(-2,4,1)); doc.FinishEdit();
    const Vector3 world=child->GetWorldPosition(),scale=child->GetWorldScale(); const Quaternion rotation=child->GetWorldRotation();
    check(doc.Reparent(childID,parentID),"reparent through core scene graph");
    check(child->GetParent()==parent && (child->GetWorldPosition()-world).Length()<0.0001f && (child->GetWorldScale()-scale).Length()<0.0001f && child->GetWorldRotation().Equals(rotation),"reparent preserves world TRS");
    check(!doc.Reparent(parentID,childID),"parenting cycle rejected");
    check(!doc.Reparent(childID,childID),"self parenting rejected");
    check(!doc.Reparent(doc.GetScene()->GetID(),childID),"scene root cannot be reparented");
    check(!doc.Reparent(childID,parentID),"same parent is a no-op");
    check(!doc.Reparent(999999,parentID) && !doc.Reparent(childID,999999),"missing object rejected");
    check(doc.Undo() && doc.GetScene()->GetNode(childID)->GetParent()==doc.GetScene(),"reparent undo");
    check(doc.Redo() && doc.GetScene()->GetNode(childID)->GetParent()->GetID()==parentID,"reparent redo");
    check(doc.Reparent(childID,doc.GetScene()->GetID()),"drop on World returns object to scene root");
    parent=doc.GetScene()->GetNode(parentID); doc.BeginEdit(); parent->SetScale(Vector3::ZERO); doc.FinishEdit();
    check(!doc.Reparent(childID,parentID),"singular parent rejected");
    doc.BeginEdit(); parent->SetScale(Vector3(-1,1,1)); doc.FinishEdit();
    check(!doc.Reparent(childID,parentID),"mirrored parent rejected explicitly");
    unsigned componentTypes=0; bool foundCamera=false,foundRigidBody=false;
    for (const auto& factory:context->GetObjectFactories())
        if (factory.second_->GetTypeInfo()->IsTypeOf(Component::GetTypeStatic()))
        { ++componentTypes; foundCamera|=factory.second_->GetFactoryTypeName()=="Camera"; foundRigidBody|=factory.second_->GetFactoryTypeName()=="RigidBody"; }
    check(componentTypes>20 && foundCamera && foundRigidBody,"component picker derives supported types from core registry");
    doc.Select(childID); check(doc.AddComponent("RigidBody")!=nullptr,"registry component can be attached");
    check(!doc.AddComponent("RigidBody"),"duplicate component prevented");
    const auto beforeModel=doc.Snapshot(); check(!doc.AddModel("Models/DoesNotExist.mdl") && doc.Snapshot()==beforeModel,"failed model placement preserves scene");
    char pattern[]="/tmp/hell-authoring-XXXXXX"; char* directory=mkdtemp(pattern); check(directory!=nullptr,"model fixture directory");
    if (directory)
    {
        const std::string root=directory; std::string error; auto* cache=context->GetSubsystem<ResourceCache>(); cache->AddResourceDir(directory);
        check(SaveAsset(root,"Triangle.obj","v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n",false,error),"OBJ fixture");
        check(ImportOBJ(context,root,root+"/Triangle.obj","Models/AuthoringTriangle.mdl",ImportSettings(),error),"native mesh import fixture");
        Node* model=doc.AddModel("Models/AuthoringTriangle.mdl",Vector3(2,3,4)); const unsigned modelID=model ? model->GetID() : 0;
        check(model && model->GetComponent<StaticModel>() && model->GetComponent<StaticModel>()->GetModel(),"resource-drop model placement uses core StaticModel");
        check(model && model->GetPosition()==Vector3(2,3,4),"model drop position participates in same edit transaction");
        check(doc.GetSelection() && doc.GetSelection()->GetID()==modelID,"placed mesh selected");
        check(doc.Undo() && !doc.GetScene()->GetNode(modelID),"model placement undo");
        check(doc.Redo() && doc.GetScene()->GetNode(modelID)->GetComponent<StaticModel>(),"model placement redo");
        cache->RemoveResourceDir(directory); context->GetSubsystem<FileSystem>()->RemoveDir(directory,true);
    }
    std::printf("HELL_AUTHORING_TESTS: %d checks, %d failures\n",checks,failures); return failures ? 1 : 0;
}
