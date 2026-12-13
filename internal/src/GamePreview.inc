std::mutex gamePreviewMutex;
std::shared_ptr<const RobotData> gamePreviewModel;
std::atomic<const char*> gamePreviewStatus{"Open the menu in a match to load your model"};
std::shared_ptr<const RobotData> CopyGamePreview(){std::lock_guard<std::mutex> guard(gamePreviewMutex);return gamePreviewModel;}
struct PreviewArrayRoot {
    GcHandle root=0;
    explicit PreviewArrayRoot(uintptr_t object){if(object&&GcAvailable())root=api.gcNew(reinterpret_cast<void*>(object),false);}
    ~PreviewArrayRoot(){if(root)api.gcFree(root);}
};
struct PreviewMatrix {float v[16];};
Vec3 PreviewTransform(const PreviewMatrix& m,Vec3 p,bool position){return {m.v[0]*p.x+m.v[4]*p.y+m.v[8]*p.z+(position?m.v[12]:0),m.v[1]*p.x+m.v[5]*p.y+m.v[9]*p.z+(position?m.v[13]:0),m.v[2]*p.x+m.v[6]*p.y+m.v[10]*p.z+(position?m.v[14]:0)};}
void CaptureGamePreview(uintptr_t movement,const Controls& c){
    static uintptr_t previousModel=0;static ULONGLONG attempted=0;
    auto model=movement?Ptr(movement+0xa0):0;
    if(!model){if(previousModel){std::lock_guard<std::mutex> guard(gamePreviewMutex);gamePreviewModel.reset();}previousModel=0;gamePreviewStatus="Player model unavailable";return;}
    if(c.panic||!c.menu||!c.options.espPreview||c.options.customModel)return;
    auto now=GetTickCount64();if(model==previousModel&&now-attempted<5000)return;
    if(previousModel!=model){std::lock_guard<std::mutex> guard(gamePreviewMutex);gamePreviewModel.reset();}
    attempted=now;previousModel=model;
    auto data=std::make_shared<RobotData>();data->frameCount=1;data->clips.resize(1);
    auto modelTransform=reinterpret_cast<uintptr_t>(ObjectCall(model,"get_transform"));
    PreviewMatrix inverse{};if(!ObjectValue(modelTransform,"get_worldToLocalMatrix",inverse)){gamePreviewStatus="Model transform unavailable";return;}
    bool unreadable=false;
    for(auto renderer:Array(GetField<uintptr_t>(model,"_renderers"),128)){
        if(!UnityAlive(renderer))continue;
        auto mesh=reinterpret_cast<uintptr_t>(ObjectCall(renderer,"get_sharedMesh"));
        if(!mesh){auto componentType=CachedClass("UnityEngine","MeshFilter");
            if(componentType){auto type=api.typeObject(api.classType(componentType));void* args[]={type};auto component=reinterpret_cast<uintptr_t>(Call(TypedMethod(reinterpret_cast<void*>(Ptr(renderer)),"GetComponent",1,"Type"),reinterpret_cast<void*>(renderer),args));mesh=reinterpret_cast<uintptr_t>(ObjectCall(component,"get_sharedMesh"));}
        }
        if(!mesh)continue;
        bool readable=false;if(!ObjectValue(mesh,"get_canAccess",readable)||!readable){unreadable=true;continue;}
        auto vertices=reinterpret_cast<uintptr_t>(ObjectCall(mesh,"get_vertices"));PreviewArrayRoot verticesRoot(vertices);
        auto count=vertices?Read<size_t>(vertices+0x18):0;if(!verticesRoot.root||!count||count>60000||data->vertices+count>60000)continue;
        auto normals=reinterpret_cast<uintptr_t>(ObjectCall(mesh,"get_normals"));PreviewArrayRoot normalsRoot(normals);
        auto transform=reinterpret_cast<uintptr_t>(ObjectCall(renderer,"get_transform"));PreviewMatrix world{};
        if(!ObjectValue(transform,"get_localToWorldMatrix",world))continue;
        size_t start=data->clips[0].frames.size();
        for(size_t i=0;i<count;++i){auto vertex=Read<Vec3>(vertices+0x20+i*sizeof(Vec3));auto normal=normals&&Read<size_t>(normals+0x18)==count?Read<Vec3>(normals+0x20+i*sizeof(Vec3)):Vec3{0,0,-1};
            vertex=PreviewTransform(inverse,PreviewTransform(world,vertex,true),true);normal=PreviewTransform(inverse,PreviewTransform(world,normal,false),false);
            float length=sqrtf(normal.x*normal.x+normal.y*normal.y+normal.z*normal.z);if(length>.0001f)normal=Scale(normal,1/length);
            if(!Finite(vertex)||!Finite(normal)){gamePreviewStatus="Invalid mesh data";return;}
            data->clips[0].frames.push_back({vertex,normal});
        }
        int parts=0;if(!ObjectValue(mesh,"get_subMeshCount",parts)||parts<1||parts>32){data->clips[0].frames.resize(start);continue;}
        auto materialArray=reinterpret_cast<uintptr_t>(ObjectCall(renderer,"get_sharedMaterials"));PreviewArrayRoot materialRoot(materialArray);
        auto materials=Array(materialArray,32);bool any=false;
        for(int part=0;part<parts;++part){void* args[]={&part};auto indices=reinterpret_cast<uintptr_t>(ObjectCall(mesh,"GetIndices",1,args));PreviewArrayRoot indicesRoot(indices);
            auto indexCount=indices?Read<size_t>(indices+0x18):0;if(!indicesRoot.root||!indexCount||indexCount%3||indexCount>120000)continue;
            RobotGroup group;group.color[0]=.6f;group.color[1]=.65f;group.color[2]=.7f;group.color[3]=1;
            if(size_t(part)<materials.size()){
                auto material=materials[part];for(const char* property:{"_BaseColor","_Color","_UnlitColor"})if(ChamsHas(material,property)){
                    int id=ChamsProperty(property);void* colorArgs[]={&id};ImVec4 color{};
                    if(Value(TypedMethod(reinterpret_cast<void*>(Ptr(material)),"GetColor",1,"Int32"),reinterpret_cast<void*>(material),color,colorArgs)){group.color[0]=color.x;group.color[1]=color.y;group.color[2]=color.z;break;}
                }
            }
            for(size_t i=0;i<indexCount;++i){int index=Read<int>(indices+0x20+i*4);if(index<0||size_t(index)>=count){group.indices.clear();break;}group.indices.push_back(int(start)+index);}
            if(!group.indices.empty()){data->groups.push_back(std::move(group));any=true;}
        }
        if(any)data->vertices=unsigned(data->clips[0].frames.size());else data->clips[0].frames.resize(start);
    }
    if(unreadable||data->groups.empty()){
        {std::lock_guard<std::mutex> guard(gamePreviewMutex);gamePreviewModel.reset();}
        gamePreviewStatus=unreadable?"Game mesh is not CPU readable (Read/Write disabled)":"Game mesh unavailable";return;
    }
    Vec3 low=data->clips[0].frames[0].position,high=low;size_t triangles=0;
    for(auto& vertex:data->clips[0].frames){auto p=vertex.position;low={std::min(low.x,p.x),std::min(low.y,p.y),std::min(low.z,p.z)};high={std::max(high.x,p.x),std::max(high.y,p.y),std::max(high.z,p.z)};}
    for(auto& group:data->groups)triangles+=group.indices.size()/3;
    float height=high.y-low.y;if(height<.1f||height>20||triangles>40000){gamePreviewStatus="Model exceeds preview limits";return;}
    for(auto& vertex:data->clips[0].frames){vertex.position.x=(vertex.position.x-(low.x+high.x)*.5f)*1.8f/height;vertex.position.y=(vertex.position.y-low.y)*1.8f/height;vertex.position.z=(vertex.position.z-(low.z+high.z)*.5f)*1.8f/height;}
    data->valid=true;{std::lock_guard<std::mutex> guard(gamePreviewMutex);gamePreviewModel=std::move(data);}gamePreviewStatus="";
}
