// Main-thread-only camera and local cosmetic geometry. No network state changes.
const void* TypedMethod(void* klass,const char* name,int count,const char* firstType){
    if(!klass||!api.methods||!api.paramCount||!api.param||!api.typeClass)return nullptr;
    for(;klass;klass=api.parent(klass)){void* iterator=nullptr;
        while(auto method=api.methods(klass,&iterator)){
            if(strcmp(api.methodName(method),name)||int(api.paramCount(method))!=count)continue;
            auto type=count?api.typeClass(api.param(method,0)):nullptr;
            if(!firstType||(type&&!strcmp(api.name(type),firstType)))return method;
        }
    }return nullptr;
}
bool ReferenceSet(uintptr_t object,const char* property,uintptr_t value){void* args[]={reinterpret_cast<void*>(value)};return Invoke(ObjectMethod(object,property,1),object,args);}
struct RobotVertex {Vec3 position,normal;};
struct RobotGroup {float color[4];std::vector<int> indices;};
struct RobotClip {float duration=1;std::vector<RobotVertex> frames;};
struct RobotData {unsigned vertices=0,frameCount=0;std::vector<RobotGroup> groups;std::vector<RobotClip> clips;bool valid=false;};
RobotData robotData;
bool LoadRobot(){
    if(robotData.valid)return true;
    auto blob=resources::Get(111);if(!blob.data||blob.size<20)return false;
    auto cursor=static_cast<const unsigned char*>(blob.data),end=cursor+blob.size;
    auto take=[&](void* target,size_t size){if(size>size_t(end-cursor))return false;memcpy(target,cursor,size);cursor+=size;return true;};
    char magic[4]{};unsigned groups=0,clips=0;RobotData data;
    if(!take(magic,4)||memcmp(magic,"IHR1",4)||!take(&data.vertices,4)||!take(&groups,4)||!take(&clips,4)||!take(&data.frameCount,4))return false;
    if(!data.vertices||data.vertices>50000||!groups||groups>16||clips!=3||!data.frameCount||data.frameCount>120)return false;
    for(unsigned i=0;i<groups;++i){RobotGroup group;unsigned count=0;if(!take(group.color,16)||!take(&count,4)||count>300000||count%3)return false;
        group.indices.resize(count);if(!take(group.indices.data(),count*4))return false;
        for(int index:group.indices)if(index<0||unsigned(index)>=data.vertices)return false;
        data.groups.push_back(std::move(group));
    }
    for(unsigned i=0;i<clips;++i){RobotClip clip;if(!take(&clip.duration,4)||!std::isfinite(clip.duration)||clip.duration<=0)return false;
        clip.frames.resize(size_t(data.vertices)*data.frameCount);if(!take(clip.frames.data(),clip.frames.size()*sizeof(RobotVertex)))return false;
        for(auto& vertex:clip.frames)if(!Finite(vertex.position)||!Finite(vertex.normal))return false;
        data.clips.push_back(std::move(clip));
    }
    if(cursor!=end)return false;data.valid=true;robotData=std::move(data);return true;
}
struct RobotInstance {
    std::vector<GcHandle> roots;std::vector<uintptr_t> destroy;
    uintptr_t object=0,transform=0,mesh=0,positions=0,normals=0;int lastClip=-1,lastFrame=-1;ULONGLONG attempted=0;
} robot;
uintptr_t KeepRobot(uintptr_t object,bool destroy=false){
    if(!object)return 0;auto root=api.gcNew(reinterpret_cast<void*>(object),false);if(!root)return 0;
    robot.roots.push_back(root);if(destroy)robot.destroy.push_back(object);return object;
}
void DestroyRobot(){
    auto destroy=StaticMethod("UnityEngine","Object","Destroy",1);
    for(auto object:robot.destroy)if(UnityAlive(object)){void* args[]={reinterpret_cast<void*>(object)};Invoke(destroy,0,args);}
    for(auto handle:robot.roots)api.gcFree(handle);auto attempted=robot.attempted;robot={};robot.attempted=attempted;
}
uintptr_t NewRobotObject(const char* type,const char* parameterType=nullptr,uintptr_t parameter=0){
    auto klass=CachedClass("UnityEngine",type);auto ctor=TypedMethod(klass,".ctor",parameterType?1:0,parameterType);
    if(!klass||!ctor)return 0;auto object=KeepRobot(reinterpret_cast<uintptr_t>(api.objectNew(klass)),true);if(!object)return 0;
    void* args[]={reinterpret_cast<void*>(parameter)};return Invoke(ctor,object,parameterType?args:nullptr)?object:0;
}
uintptr_t RobotArray(const char* ns,const char* type,size_t count){
    auto klass=CachedClass(ns,type);return klass?KeepRobot(reinterpret_cast<uintptr_t>(api.arrayNew(klass,count))):0;
}
uintptr_t AddRobotComponent(const char* name){
    auto klass=CachedClass("UnityEngine",name);if(!klass)return 0;
    auto type=api.typeObject(api.classType(klass));void* args[]={type};return reinterpret_cast<uintptr_t>(ObjectCall(robot.object,"AddComponent",1,args));
}
bool UpdateRobotMesh(int clip,int frame){
    if(robot.lastClip==clip&&robot.lastFrame==frame)return true;
    auto& data=robotData.clips[clip].frames;size_t offset=size_t(frame)*robotData.vertices;
    for(unsigned i=0;i<robotData.vertices;++i){
        if(!Write(robot.positions+0x20+i*sizeof(Vec3),data[offset+i].position)||!Write(robot.normals+0x20+i*sizeof(Vec3),data[offset+i].normal))return false;
    }
    if(!ReferenceSet(robot.mesh,"set_vertices",robot.positions)||!ReferenceSet(robot.mesh,"set_normals",robot.normals))return false;
    if(!Invoke(ObjectMethod(robot.mesh,"RecalculateBounds"),robot.mesh))return false;
    robot.lastClip=clip;robot.lastFrame=frame;return true;
}
bool CreateRobot(uintptr_t sourceMaterial){
    if(!GcAvailable()||!api.objectNew||!api.arrayNew||!api.stringNew||!LoadRobot())return false;
    robot.object=NewRobotObject("GameObject","String",reinterpret_cast<uintptr_t>(api.stringNew("INHOOK local RobotExpressive")));
    if(!robot.object)return false;
    Set(robot.object,"set_layer",2); // Ignore Raycast: cosmetic never participates in aiming/collision.
    robot.transform=reinterpret_cast<uintptr_t>(ObjectCall(robot.object,"get_transform"));
    auto filter=AddRobotComponent("MeshFilter"),renderer=AddRobotComponent("MeshRenderer");
    robot.mesh=NewRobotObject("Mesh");robot.positions=RobotArray("UnityEngine","Vector3",robotData.vertices);robot.normals=RobotArray("UnityEngine","Vector3",robotData.vertices);
    if(!robot.transform||!filter||!renderer||!robot.mesh||!robot.positions||!robot.normals)return false;
    if(!UpdateRobotMesh(0,0)||!Set(robot.mesh,"set_subMeshCount",int(robotData.groups.size())))return false;
    auto triangles=TypedMethod(reinterpret_cast<void*>(Ptr(robot.mesh)),"SetTriangles",2,"Int32[]");if(!triangles)return false;
    auto materials=RobotArray("UnityEngine","Material",robotData.groups.size());if(!materials)return false;
    auto shaderMethod=TypedMethod(CachedClass("UnityEngine","Shader"),"Find",1,"String");
    auto shaderName=api.stringNew("HDRP/Lit");void* shaderArgs[]={shaderName};auto shader=reinterpret_cast<uintptr_t>(Call(shaderMethod,nullptr,shaderArgs));
    for(size_t i=0;i<robotData.groups.size();++i){auto& group=robotData.groups[i];
        auto indices=RobotArray("System","Int32",group.indices.size());if(!indices)return false;
        for(size_t j=0;j<group.indices.size();++j)if(!Write(indices+0x20+j*4,group.indices[j]))return false;
        int submesh=int(i);void* args[]={reinterpret_cast<void*>(indices),&submesh};if(!Invoke(triangles,robot.mesh,args))return false;
        auto material=shader?NewRobotObject("Material","Shader",shader):NewRobotObject("Material","Material",sourceMaterial);if(!material)return false;
        auto setColor=TypedMethod(reinterpret_cast<void*>(Ptr(material)),"SetColor",2,"String");
        if(!setColor)return false;
        for(const char* property:{"_BaseColor","_Color","_UnlitColor"}){auto name=api.stringNew(property);void* colorArgs[]={name,group.color};Invoke(setColor,material,colorArgs);}
        if(!Write(materials+0x20+i*8,material))return false;
    }
    return ReferenceSet(filter,"set_sharedMesh",robot.mesh)&&ReferenceSet(renderer,"set_sharedMaterials",materials);
}
struct LocalRendererState {GcHandle root;bool enabled;int shadows;};
std::vector<LocalRendererState> localRenderers;uintptr_t localModel=0;GcHandle localModelRoot=0;float localModelFade=1;bool localModelVisible=false;
struct HiddenViewmodel {GcHandle renderer;bool enabled;};
std::map<uintptr_t,HiddenViewmodel> hiddenViewmodels;
void HideLocalViewmodels(){
    for(auto viewmodel:FindScene("InventorySystem.Items","ItemViewmodelBase",750)){
        bool local=false;if(!ObjectValue(viewmodel,"get_IsLocal",local)||!local)continue;
        auto object=reinterpret_cast<uintptr_t>(ObjectCall(viewmodel,"get_gameObject"));auto klass=CachedClass("UnityEngine","Renderer");if(!object||!klass)continue;
        auto type=api.typeObject(api.classType(klass));bool inactive=false;void* args[]={type,&inactive};
        auto method=TypedMethod(reinterpret_cast<void*>(Ptr(object)),"GetComponentsInChildren",2,"Type");
        for(auto renderer:Array(reinterpret_cast<uintptr_t>(Call(method,reinterpret_cast<void*>(object),args)),128)){
            if(!hiddenViewmodels.count(renderer)){bool enabled=false;if(ObjectValue(renderer,"get_enabled",enabled))if(auto root=api.gcNew(reinterpret_cast<void*>(renderer),false))hiddenViewmodels[renderer]={root,enabled};}
            if(hiddenViewmodels.count(renderer))Set(renderer,"set_enabled",false);
        }
    }
}
void RestoreLocalBody(){
    for(auto& pair:hiddenViewmodels){auto& saved=pair.second;auto renderer=reinterpret_cast<uintptr_t>(api.gcTarget(saved.renderer));if(UnityAlive(renderer))Set(renderer,"set_enabled",saved.enabled);api.gcFree(saved.renderer);}hiddenViewmodels.clear();
    for(auto& saved:localRenderers){auto renderer=reinterpret_cast<uintptr_t>(api.gcTarget(saved.root));
        if(UnityAlive(renderer)){Set(renderer,"set_enabled",saved.enabled);Set(renderer,"set_shadowCastingMode",saved.shadows);}api.gcFree(saved.root);
    }localRenderers.clear();
    if(localModelRoot){auto model=reinterpret_cast<uintptr_t>(api.gcTarget(localModelRoot));if(UnityAlive(model)){Set(model,"set_IsVisible",localModelVisible);Set(model,"set_Fade",localModelFade);}api.gcFree(localModelRoot);}
    localModelRoot=0;localModel=0;
}
void RestoreCameraModel(){RestoreLocalBody();DestroyRobot();}
std::atomic<const char*> cameraModelStatus{""};
void CameraAndModel(const Controls& c,uintptr_t local,uintptr_t movement,uintptr_t cameraTransformObject){
    bool on=GcAvailable()&&c.thirdPerson&&!c.panic&&local&&movement&&cameraTransformObject&&!c.freecam;
    if(!on){RestoreCameraModel();cameraModelStatus="";return;}
    if(!CaptureFrameCamera(cameraTransformObject)){RestoreCameraModel();cameraModelStatus="Camera baseline unavailable";return;}
    auto model=Ptr(movement+0xa0);if(!UnityAlive(model)){RestoreCameraModel();cameraModelStatus="Local body unavailable";return;}
    if(localModel!=model){RestoreCameraModel();localModel=model;localModelRoot=api.gcNew(reinterpret_cast<void*>(model),false);
        ObjectValue(model,"get_Fade",localModelFade);ObjectValue(model,"get_IsVisible",localModelVisible);
        for(auto renderer:Array(GetField<uintptr_t>(model,"_renderers"),128)){bool enabled=true;int shadows=1;
            if(!ObjectValue(renderer,"get_enabled",enabled)||!ObjectValue(renderer,"get_shadowCastingMode",shadows))continue;
            if(auto root=api.gcNew(reinterpret_cast<void*>(renderer),false))localRenderers.push_back({root,enabled,shadows});
        }
    }
    Vec3 eye{},forward{};if(!ObjectValue(cameraTransformObject,"get_position",eye)||!ObjectValue(cameraTransformObject,"get_forward",forward)||!Finite(eye)||!Finite(forward)){RestoreCameraModel();cameraModelStatus="Camera transform unavailable";return;}
    float length=std::clamp(c.options.cameraDistance,50,600)/100.f;
    Vec3 desired=ThirdPersonTarget(eye,forward,length,c.options.cameraHeight/100.f);
    if(c.options.cameraCollision){Vec3 delta=Add(desired,Scale(eye,-1));float distance=Distance(eye,desired);ShotHit hit{};bool collided=false;
        auto sphere=StaticMethod("UnityEngine","Physics","SphereCast",7);float radius=.15f;int mask=-5,ignore=1;
        Vec3 direction=Scale(delta,1/std::max(.001f,distance));void* args[]={&eye,&radius,&direction,&hit,&distance,&mask,&ignore};
        if(!sphere||!Value(sphere,nullptr,collided,args)){RestoreCameraModel();cameraModelStatus="Camera collision API unavailable";return;}
        if(collided)desired=Add(eye,Scale(direction,std::max(0.f,hit.distance-.05f)));
    }
    if(!Finite(desired)||!Set(cameraTransformObject,"set_position",desired)){RestoreCameraModel();cameraModelStatus="Camera update failed";return;}
    HideLocalViewmodels();
    bool custom=c.options.customModel;
    if(custom&&!UnityAlive(robot.object)){
        if(robot.object)DestroyRobot();auto now=GetTickCount64();
        if(!robot.attempted||now-robot.attempted>5000){robot.attempted=now;uintptr_t material=0;
            if(!localRenderers.empty())material=reinterpret_cast<uintptr_t>(ObjectCall(reinterpret_cast<uintptr_t>(api.gcTarget(localRenderers[0].root)),"get_sharedMaterial"));
            if(!CreateRobot(material))DestroyRobot();
        }
    }
    if(!custom&&robot.object)DestroyRobot();
    bool ready=custom&&UnityAlive(robot.object);Set(model,"set_IsVisible",true);Set(model,"set_Fade",1.f);
    for(auto& saved:localRenderers){auto renderer=reinterpret_cast<uintptr_t>(api.gcTarget(saved.root));if(UnityAlive(renderer)){Set(renderer,"set_enabled",!ready);if(!ready)Set(renderer,"set_shadowCastingMode",1);}}
    if(ready){
        Vec3 feet=Read<Vec3>(movement+0xe4);float yaw=0;auto look=Ptr(movement+0x88);ObjectValue(look,"get_CurrentHorizontal",yaw);
        Set(robot.transform,"set_position",feet);Set(robot.transform,"set_eulerAngles",Vec3{0,yaw+180.f,0});
        float scale=std::clamp(c.options.modelScale,50,150)/100.f;Set(robot.transform,"set_localScale",Vec3{scale,scale,scale});
        auto motor=Ptr(movement+0x78);Vec3 velocity{};ObjectValue(motor,"get_Velocity",velocity);float speed=sqrtf(velocity.x*velocity.x+velocity.z*velocity.z);int clip=speed<.15f?0:speed>4?2:1;
        auto& animation=robotData.clips[clip];int frame=int(fmod(GetTickCount64()/1000.,animation.duration)/animation.duration*robotData.frameCount)%int(robotData.frameCount);
        if(!UpdateRobotMesh(clip,frame)){RestoreCameraModel();cameraModelStatus="Custom mesh update failed";return;}
    }
    cameraModelStatus=custom&&!ready?"Robot unavailable; original body shown":"";
}
