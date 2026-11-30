#include "AssetPipeline.h"
#include <Atomic/Graphics/Geometry.h>
#include <Atomic/Graphics/VertexBuffer.h>
#include <Atomic/Graphics/IndexBuffer.h>
#include <Atomic/IO/VectorBuffer.h>
#include <Atomic/Resource/ResourceCache.h>
#include <Atomic/Resource/XMLFile.h>
#include <Atomic/IO/File.h>
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstring>
#include <fstream>
#include <sstream>
#include <limits>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace Hell
{
using namespace Atomic;
namespace
{
const unsigned maxVertices = 1500000;
bool Finite(const Vector3& v) { return std::isfinite(v.x_) && std::isfinite(v.y_) && std::isfinite(v.z_); }
struct Corner { int p = -1, uv = -1, n = -1; };
bool Index(const std::string& token, size_t count, int& result)
{
    if (token.empty()) return false;
    char* end = nullptr; errno = 0;
    const long v = strtol(token.c_str(), &end, 10);
    if (errno || *end || !v || v < -static_cast<long>(count) || v > static_cast<long>(count)) return false;
    result = v > 0 ? static_cast<int>(v-1) : static_cast<int>(count)+static_cast<int>(v);
    return true;
}
bool ParseCorner(const std::string& token, size_t p, size_t uv, size_t n, Corner& c)
{
    const auto slash = token.find('/');
    if (!Index(token.substr(0,slash),p,c.p)) return false;
    if (slash == std::string::npos) return true;
    const auto second = token.find('/',slash+1);
    const std::string tex = token.substr(slash+1, second == std::string::npos ? second : second-slash-1);
    if (!tex.empty() && !Index(tex,uv,c.uv)) return false;
    if (second != std::string::npos)
    {
        if (token.find('/',second+1) != std::string::npos || !Index(token.substr(second+1),n,c.n)) return false;
    }
    return true;
}
std::string BufferString(const VectorBuffer& buffer)
{
    return std::string(reinterpret_cast<const char*>(buffer.GetData()),buffer.GetSize());
}
bool ResourceCollision(Context* context, const std::string& name, std::string& error)
{
    if (context->GetSubsystem<ResourceCache>()->Exists(name.c_str()))
    { error = "A resource with this name already exists. Choose a new output name."; return true; }
    return false;
}
int AssetDirectory(const std::string& root, const std::string& name, std::string& leaf, std::string& error)
{
    if (!ValidResourceName(name)) { error = "Use a relative resource name without empty, dot, or parent segments."; return -1; }
    int dir = open(root.c_str(),O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
    if (dir < 0) { error = "Resource root cannot be opened."; return -1; }
    size_t start = 0, end;
    while ((end = name.find('/',start)) != std::string::npos)
    {
        const std::string part = name.substr(start,end-start);
        if (mkdirat(dir,part.c_str(),0755) && errno != EEXIST)
        { close(dir); error = "Cannot create output directory."; return -1; }
        int next = openat(dir,part.c_str(),O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
        close(dir); dir = next;
        if (dir < 0) { error = "Output directories must be real directories, not symlinks."; return -1; }
        start = end+1;
    }
    leaf = name.substr(start);
    return dir;
}
void RemoveOutput(const std::string& root, const std::string& name)
{
    std::string leaf,error; int dir = AssetDirectory(root,name,leaf,error);
    if (dir >= 0) { unlinkat(dir,leaf.c_str(),0); close(dir); }
}
}

bool ValidResourceName(const std::string& name)
{
    if (name.empty() || name.size()>900 || name.front()=='/' || name.find('\\')!=std::string::npos || name.find(':')!=std::string::npos) return false;
    for (unsigned char c : name) if (c<32 || c==127) return false;
    std::istringstream parts(name); std::string part;
    while (std::getline(parts,part,'/')) if (part.empty() || part=="." || part=="..") return false;
    return name.back()!='/';
}

bool ParseOBJ(const std::string& text, const ImportSettings& settings, MeshData& output, std::string& error)
{
    MeshData mesh; error.clear();
    if (text.size()>64*1024*1024 || !std::isfinite(settings.scale) || settings.scale<0.0001f || settings.scale>10000)
    { error = "OBJ exceeds 64 MiB or import scale is outside 0.0001..10000."; return false; }
    std::vector<Vector3> positions,normals; std::vector<Vector2> uvs;
    std::istringstream input(text); std::string line; unsigned lineNo=0; bool materials=false, smoothing=false;
    const auto fail = [&](const std::string& why) { error = "OBJ line "+std::to_string(lineNo)+": "+why; return false; };
    while (std::getline(input,line))
    {
        ++lineNo;
        if (line.size()>1024*1024) return fail("line is too long.");
        const auto comment=line.find('#'); if (comment!=std::string::npos) line.resize(comment);
        std::istringstream values(line); std::string kind; if (!(values>>kind)) continue;
        if (kind=="v" || kind=="vn")
        {
            Vector3 v; if (!(values>>v.x_>>v.y_>>v.z_) || !Finite(v)) return fail("invalid vertex or normal.");
            std::string extra; if (values>>extra) return fail("vertex colors and homogeneous vertices are not supported.");
            if (kind=="v") { v*=settings.scale; if (!Finite(v) || v.Length()>1e8f) return fail("position is too large."); }
            else { if (v.LengthSquared()<1e-12f) return fail("zero normal."); v.Normalize(); }
            if (settings.flipZ) v.z_=-v.z_;
            auto& target=kind=="v" ? positions : normals; target.push_back(v);
            if (target.size()>maxVertices) return fail("too many vertices.");
        }
        else if (kind=="vt")
        {
            Vector2 uv; if (!(values>>uv.x_>>uv.y_) || !std::isfinite(uv.x_) || !std::isfinite(uv.y_)) return fail("invalid UV.");
            std::string extra; if (values>>extra) return fail("three-dimensional texture coordinates are not supported.");
            if (settings.flipV) uv.y_=1-uv.y_; uvs.push_back(uv);
            if (uvs.size()>maxVertices) return fail("too many UVs.");
        }
        else if (kind=="f")
        {
            std::vector<Corner> face; std::string token;
            while (values>>token) { Corner c; if (!ParseCorner(token,positions.size(),uvs.size(),normals.size(),c)) return fail("invalid or out-of-range face index."); face.push_back(c); if (face.size()>256) return fail("face exceeds 256 corners."); }
            if (face.size()<3) return fail("face needs at least three corners.");
            const Vector3 origin=positions[face[0].p];
            Vector3 normal=(positions[face[1].p]-origin).CrossProduct(positions[face[2].p]-origin);
            if (normal.LengthSquared()<1e-24f) return fail("degenerate face; triangulate the mesh in your modeller.");
            normal.Normalize();
            float extent=0; for (const Corner& c:face) extent=std::max(extent,(positions[c.p]-origin).Length());
            for (size_t i=0;i<face.size();++i)
            {
                const Vector3 a=positions[face[i].p], b=positions[face[(i+1)%face.size()].p], c=positions[face[(i+2)%face.size()].p];
                if (Abs((a-origin).DotProduct(normal))>std::max(1e-5f,extent*1e-4f)) return fail("non-planar polygon; triangulate it before importing.");
                if ((b-a).CrossProduct(c-b).DotProduct(normal)<=1e-10f) return fail("concave, repeated, or collinear polygon corners; triangulate before importing.");
                for (const Corner& corner:face)
                    if ((b-a).CrossProduct(positions[corner.p]-a).DotProduct(normal)<-std::max(1e-10f,extent*extent*1e-6f))
                        return fail("self-intersecting or non-convex polygon; triangulate before importing.");
            }
            if (mesh.vertices.size()+(face.size()-2)*3>maxVertices) return fail("mesh exceeds 500,000 triangles.");
            // Preserve the source front face; reflecting one axis requires reversing winding.
            for (size_t i=1;i+1<face.size();++i)
            {
                const size_t corners[]={0,settings.flipZ ? i+1 : i,settings.flipZ ? i : i+1};
                for (size_t index:corners)
                {
                    const Corner& c=face[index]; MeshVertex v;
                    v.position=positions[c.p]; v.uv=c.uv>=0 ? uvs[c.uv] : Vector2::ZERO;
                    v.normal=c.n>=0 && !settings.recalculateNormals ? normals[c.n] : (settings.flipZ ? -normal : normal);
                    mesh.vertices.push_back(v); mesh.bounds.Merge(v.position);
                }
                ++mesh.triangles;
            }
        }
        else if (kind=="mtllib" || kind=="usemtl") materials=true;
        else if (kind=="s") smoothing=true;
        else if (kind!="o" && kind!="g") return fail("unsupported OBJ statement '"+kind+"'. Static polygon meshes only.");
    }
    if (!mesh.triangles) { error="OBJ has no polygon faces."; return false; }
    if (materials) mesh.warnings+="MTL/material groups are not imported; assign a material after import. ";
    if (smoothing) mesh.warnings+="Smoothing groups are not evaluated; missing/recalculated normals are flat shaded. ";
    output=std::move(mesh); return true;
}

SharedPtr<Model> BuildModel(Context* context, const MeshData& mesh, std::string& error)
{
    if (mesh.vertices.empty() || mesh.vertices.size()>maxVertices) { error="Empty or oversized mesh."; return {}; }
    SharedPtr<VertexBuffer> vb(new VertexBuffer(context)); SharedPtr<IndexBuffer> ib(new IndexBuffer(context));
    vb->SetShadowed(true); ib->SetShadowed(true);
    static_assert(sizeof(MeshVertex)==8*sizeof(float),"Mesh vertex layout");
    std::vector<unsigned> indices(mesh.vertices.size()); for (unsigned i=0;i<indices.size();++i) indices[i]=i;
    if (!vb->SetSize(mesh.vertices.size(),MASK_POSITION|MASK_NORMAL|MASK_TEXCOORD1) || !vb->SetData(mesh.vertices.data()) ||
        !ib->SetSize(indices.size(),true) || !ib->SetData(indices.data())) { error="Cannot allocate model buffers."; return {}; }
    SharedPtr<Geometry> geometry(new Geometry(context)); geometry->SetVertexBuffer(0,vb); geometry->SetIndexBuffer(ib);
    if (!geometry->SetDrawRange(TRIANGLE_LIST,0,indices.size())) { error="Invalid model geometry."; return {}; }
    SharedPtr<Model> model(new Model(context)); Vector<SharedPtr<VertexBuffer>> vbs; vbs.Push(vb); Vector<SharedPtr<IndexBuffer>> ibs; ibs.Push(ib);
    model->SetVertexBuffers(vbs,PODVector<unsigned>(),PODVector<unsigned>()); model->SetIndexBuffers(ibs);
    model->SetNumGeometries(1); model->SetGeometry(0,0,geometry); model->SetBoundingBox(mesh.bounds); return model;
}

bool SaveAsset(const std::string& root, const std::string& relative, const std::string& bytes, bool replace, std::string& error)
{
    error.clear(); std::string leaf; int dir=AssetDirectory(root,relative,leaf,error); if (dir<0) return false;
    struct stat info;
    if (fstatat(dir,leaf.c_str(),&info,AT_SYMLINK_NOFOLLOW)==0 && (!replace || !S_ISREG(info.st_mode)))
    { close(dir); error="Output exists or is not a regular file; nothing was overwritten."; return false; }
    static unsigned serial=0; const std::string temporary=".hell-asset-"+std::to_string(getpid())+"-"+std::to_string(++serial);
    int fd=openat(dir,temporary.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0644);
    if (fd<0) { close(dir); error="Cannot create temporary asset file."; return false; }
    size_t written=0; bool ok=true;
    while (written<bytes.size()) { ssize_t n=write(fd,bytes.data()+written,bytes.size()-written); if (n<0 && errno==EINTR) continue; if (n<=0) { ok=false; break; } written+=n; }
    if (fsync(fd)) ok=false; if (close(fd)) ok=false;
    if (ok) ok=replace ? renameat(dir,temporary.c_str(),dir,leaf.c_str())==0 : linkat(dir,temporary.c_str(),dir,leaf.c_str(),0)==0;
    unlinkat(dir,temporary.c_str(),0); fsync(dir); close(dir);
    if (!ok) error="Cannot publish asset (write failure or output already exists).";
    return ok;
}

bool ImportOBJ(Context* context, const std::string& root, const std::string& source, const std::string& output, const ImportSettings& settings, std::string& message)
{
    if (source.empty() || source.front()!='/' || source.size()>=1024) { message="Choose an absolute source OBJ path shorter than 1024 characters."; return false; }
    if (!ValidResourceName(output) || output.size()<5 || output.substr(output.size()-4)!=".mdl") { message="Output must be a relative .mdl resource name."; return false; }
    if (ResourceCollision(context,output,message) || ResourceCollision(context,output+".import.xml",message)) return false;
    struct stat info; if (stat(source.c_str(),&info) || !S_ISREG(info.st_mode) || info.st_size>64*1024*1024) { message="Choose a regular OBJ file no larger than 64 MiB."; return false; }
    std::ifstream file(source,std::ios::binary); if (!file) { message="Cannot read source OBJ."; return false; }
    std::string text; text.resize(static_cast<size_t>(info.st_size));
    if (!text.empty() && !file.read(&text[0],text.size())) { message="Source changed or could not be read completely."; return false; }
    if (file.peek()!=std::char_traits<char>::eof()) { message="Source grew during import; retry with a stable file."; return false; }
    MeshData mesh;
    if (!ParseOBJ(text,settings,mesh,message)) return false;
    auto model=BuildModel(context,mesh,message); if (!model) return false;
    VectorBuffer data; if (!model->Save(data)) { message="Engine model serialization failed."; return false; }
    XMLFile sidecar(context); auto xml=sidecar.CreateRoot("hell-import"); xml.SetInt("version",1); xml.SetAttribute("format","obj");
    xml.SetAttribute("source",source.c_str()); xml.SetAttribute("output",output.c_str()); xml.SetFloat("scale",settings.scale);
    xml.SetBool("flipZ",settings.flipZ); xml.SetBool("flipV",settings.flipV); xml.SetBool("recalculateNormals",settings.recalculateNormals);
    VectorBuffer metadata; if (!sidecar.Save(metadata)) { message="Import settings serialization failed."; return false; }
    if (!SaveAsset(root,output,BufferString(data),false,message)) return false;
    if (!SaveAsset(root,output+".import.xml",BufferString(metadata),false,message)) { RemoveOutput(root,output); return false; }
    message="Imported "+std::to_string(mesh.triangles)+" triangles. "+mesh.warnings; return true;
}

bool ReadImportSettings(const std::string& path, ImportSettings& settings, std::string& source, std::string& output, std::string& error)
{
    struct stat info;
    if (stat(path.c_str(),&info) || !S_ISREG(info.st_mode) || info.st_size>65536) { error="Import settings must be a regular XML file no larger than 64 KiB."; return false; }
    Context context; XMLFile file(&context); File input(&context,path.c_str(),FILE_READ);
    if (!input.IsOpen() || input.GetSize()>65536 || !file.Load(input)) { error="Cannot read import settings XML."; return false; }
    auto xml=file.GetRoot(); ImportSettings candidate;
    candidate.scale=xml.GetFloat("scale"); candidate.flipZ=xml.GetBool("flipZ"); candidate.flipV=xml.GetBool("flipV"); candidate.recalculateNormals=xml.GetBool("recalculateNormals");
    const std::string newOutput=xml.GetAttribute("output").CString();
    const std::string newSource=xml.GetAttribute("source").CString();
    if (xml.GetName()!="hell-import" || xml.GetInt("version")!=1 || xml.GetAttribute("format")!="obj" || !ValidResourceName(newOutput) || newOutput.size()<5 || newOutput.substr(newOutput.size()-4)!=".mdl" ||
        newSource.empty() || newSource.front()!='/' || newSource.size()>=1024 || !xml.HasAttribute("flipZ") || !xml.HasAttribute("flipV") || !xml.HasAttribute("recalculateNormals") ||
        !std::isfinite(candidate.scale) || candidate.scale<0.0001f || candidate.scale>10000) { error="Unsupported or invalid import settings."; return false; }
    settings=candidate; source=newSource; output=newOutput; error.clear(); return true;
}

bool SaveMaterial(Context* context, const std::string& root, const std::string& output, Material* material, bool replace, std::string& error)
{
    if (!material || !ValidResourceName(output) || output.size()<5 || output.substr(output.size()-4)!=".xml") { error="Use a relative material .xml resource name."; return false; }
    auto* cache=context->GetSubsystem<ResourceCache>();
    if (cache->Exists(output.c_str()))
    {
        char* actual=realpath(cache->GetResourceFileName(output.c_str()).CString(),nullptr); char* base=realpath(root.c_str(),nullptr);
        const bool inside=actual && base && std::string(actual).find(std::string(base)+"/")==0;
        free(actual); free(base);
        if (!inside) { error="Cannot shadow or overwrite CoreData or resources outside the mounted root."; return false; }
    }
    const auto finite4=[](const Vector4& v) { return std::isfinite(v.x_) && std::isfinite(v.y_) && std::isfinite(v.z_) && std::isfinite(v.w_); };
    if (!finite4(material->GetShaderParameter("MatDiffColor").GetVector4()) || !finite4(material->GetShaderParameter("MatSpecColor").GetVector4()))
    { error="Material contains non-finite color or shininess values."; return false; }
    const String target=(root+"/"+output).c_str();
    struct stat existing;
    if (lstat(target.CString(),&existing)==0)
    {
        if (!S_ISREG(existing.st_mode)) { error="Output is not a regular material file."; return false; }
        XMLFile xml(context); File input(context,target,FILE_READ);
        if (!input.IsOpen() || input.GetSize()>4*1024*1024 || !xml.Load(input) || xml.GetRoot().GetName()!="material")
        { error="Existing output is not a material XML file; it was not overwritten."; return false; }
    }
    VectorBuffer bytes; if (!material->Save(bytes)) { error="Material serialization failed."; return false; }
    if (!SaveAsset(root,output,BufferString(bytes),replace,error)) return false;
    if (Material* cached=cache->GetExistingResource<Material>(output.c_str())) cache->ReloadResource(cached);
    return true;
}
}
