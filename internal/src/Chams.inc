// Reversible renderer material overrides. Original game materials are never edited.
struct ChamsMaterial {uintptr_t object=0;GcHandle root=0;};
struct ChamsRenderer {GcHandle renderer=0,original=0,replacement=0;unsigned long long touched=0;bool hiddenRequested=false;};
struct ChamsChildren {GcHandle owner=0;std::vector<GcHandle> renderers;unsigned long long touched=0;};
std::array<ChamsMaterial,6> chamsMaterials;
std::map<uintptr_t,ChamsRenderer> chamsRenderers;
std::map<uintptr_t,ChamsChildren> chamsChildren;
std::atomic<const char*> chamsStatus{""};
int chamsCurrentStyle=-1;
std::array<ULONGLONG,6> chamsAttempts{};
int ChamsProperty(const char* name){
    static std::map<std::string,int> ids;auto it=ids.find(name);if(it!=ids.end())return it->second;
    int id=0;auto method=TypedMethod(CachedClass("UnityEngine","Shader"),"PropertyToID",1,"String");
    auto str=api.stringNew(name);void* args[]={str};if(!Value(method,nullptr,id,args))return 0;ids[name]=id;return id;
}
bool ChamsHas(uintptr_t material,const char* name){
    int id=ChamsProperty(name);bool found=false;void* args[]={&id};
    auto method=TypedMethod(reinterpret_cast<void*>(Ptr(material)),"HasProperty",1,"Int32");
    return id&&Value(method,reinterpret_cast<void*>(material),found,args)&&found;
}
void ChamsFloat(uintptr_t material,const char* name,float value){
    if(!ChamsHas(material,name))return;int id=ChamsProperty(name);void* args[]={&id,&value};
    Invoke(TypedMethod(reinterpret_cast<void*>(Ptr(material)),"SetFloat",2,"Int32"),material,args);
}
void ChamsColor(uintptr_t material,const char* name,const ImVec4& value){
    if(!ChamsHas(material,name))return;int id=ChamsProperty(name);void* args[]={&id,const_cast<ImVec4*>(&value)};
    Invoke(TypedMethod(reinterpret_cast<void*>(Ptr(material)),"SetColor",2,"Int32"),material,args);
}
ImVec4 ChamsTone(const Options& o,int color,float time){
    auto p=o.chamsColors[color];ImVec4 result{p[0],p[1],p[2],p[3]};
    if(o.chamsRainbow)ImGui::ColorConvertHSVtoRGB(fmodf(time*o.chamsSpeed*.005f+color*.13f,1.f),1,1,result.x,result.y,result.z);
    float luminance=result.x*.2126f+result.y*.7152f+result.z*.0722f,saturation=o.chamsSaturation*.01f,brightness=o.chamsBrightness*.01f;
    result.x=std::clamp((luminance+(result.x-luminance)*saturation)*brightness,0.f,1.f);
    result.y=std::clamp((luminance+(result.y-luminance)*saturation)*brightness,0.f,1.f);
    result.z=std::clamp((luminance+(result.z-luminance)*saturation)*brightness,0.f,1.f);
    result.w*=o.chamsOpacity*.01f;if(o.chamsStyle==3)result.w*=.3f;
    if(o.chamsPulse)result.w*=.65f+.35f*sinf(time*o.chamsSpeed*.15f);
    return result;
}
uintptr_t GetChamsMaterial(int scope,bool hidden,const Options& options){
    int slot=scope*2+hidden;auto& state=chamsMaterials[slot];if(UnityAlive(state.object))return state.object;
    auto now=GetTickCount64();if(chamsAttempts[slot]&&now-chamsAttempts[slot]<5000){chamsStatus="Requested shader unavailable; original material retained";return 0;}chamsAttempts[slot]=now;
    if(!GcAvailable()||!api.objectNew||!api.arrayNew||!api.stringNew)return 0;
    auto shaderName=api.stringNew(options.chamsStyle==0||options.chamsStyle==4?"HDRP/Unlit":"HDRP/Lit");void* args[]={shaderName};
    auto shader=reinterpret_cast<uintptr_t>(Call(TypedMethod(CachedClass("UnityEngine","Shader"),"Find",1,"String"),nullptr,args));
    if(!shader){chamsStatus="Requested HDRP shader is not loaded";return 0;}
    auto klass=CachedClass("UnityEngine","Material");auto ctor=TypedMethod(klass,".ctor",1,"Shader");if(!klass||!ctor)return 0;
    state.object=reinterpret_cast<uintptr_t>(api.objectNew(klass));state.root=state.object?api.gcNew(reinterpret_cast<void*>(state.object),false):0;
    if(!state.root){state={};return 0;}void* parameters[]={reinterpret_cast<void*>(shader)};
    if(!Invoke(ctor,state.object,parameters)){api.gcFree(state.root);state={};return 0;}
    auto keyword=api.stringNew("_SURFACE_TYPE_TRANSPARENT");void* keywordArgs[]={keyword};
    Invoke(TypedMethod(klass,"EnableKeyword",1,"String"),state.object,keywordArgs);
    ChamsFloat(state.object,"_SurfaceType",1);ChamsFloat(state.object,"_BlendMode",0);
    ChamsFloat(state.object,"_SrcBlend",5);ChamsFloat(state.object,"_DstBlend",10);
    ChamsFloat(state.object,"_AlphaSrcBlend",1);ChamsFloat(state.object,"_AlphaDstBlend",10);
    ChamsFloat(state.object,"_ZWrite",0);ChamsFloat(state.object,"_TransparentZWrite",0);
    ChamsFloat(state.object,"_CullMode",2);ChamsFloat(state.object,"_CullModeForward",2);
    Set(state.object,"set_renderQueue",hidden?2999:3000);
    if(!ChamsHas(state.object,"_ZTestTransparent")){
        chamsStatus="Shader has no configurable depth test";
        auto destroy=StaticMethod("UnityEngine","Object","Destroy",1);void* values[]={reinterpret_cast<void*>(state.object)};Invoke(destroy,0,values);api.gcFree(state.root);state={};return 0;
    }
    ReferenceSet(state.object,"set_name",reinterpret_cast<uintptr_t>(api.stringNew("INHOOK/chams")));
    ChamsFloat(state.object,"_ZTestTransparent",hidden?5.f:4.f);
    auto tint=ChamsTone(options,scope==0?(hidden?1:0):scope+1,float(GetTickCount64()%3600000)/1000.f);
    ChamsColor(state.object,"_BaseColor",tint);ChamsColor(state.object,"_Color",tint);ChamsColor(state.object,"_UnlitColor",tint);
    ChamsFloat(state.object,"_Metallic",options.chamsStyle==2?options.chamsMetallic*.01f:0);ChamsFloat(state.object,"_Smoothness",options.chamsSmoothness*.01f);
    if(options.chamsStyle==4){auto glow=tint;glow.x*=options.chamsGlow;glow.y*=options.chamsGlow;glow.z*=options.chamsGlow;ChamsColor(state.object,"_EmissiveColor",glow);}
    return state.object;
}
bool SameMaterialArray(uintptr_t left,uintptr_t right){return Array(left,64)==Array(right,64);}
void ReleaseChamsRenderer(ChamsRenderer& state){
    auto renderer=reinterpret_cast<uintptr_t>(api.gcTarget(state.renderer));
    auto original=reinterpret_cast<uintptr_t>(api.gcTarget(state.original)),replacement=reinterpret_cast<uintptr_t>(api.gcTarget(state.replacement));
    if(UnityAlive(renderer)&&original){auto current=reinterpret_cast<uintptr_t>(ObjectCall(renderer,"get_sharedMaterials"));
        bool owned=SameMaterialArray(current,replacement);
        if(!owned){auto materials=Array(current,64);owned=!materials.empty();for(auto material:materials){auto name=Text(reinterpret_cast<uintptr_t>(ObjectCall(material,"get_name")));if(name.rfind("INHOOK/chams",0)!=0){owned=false;break;}}}
        if(owned)ReferenceSet(renderer,"set_sharedMaterials",original);
    }
    api.gcFree(state.renderer);api.gcFree(state.original);api.gcFree(state.replacement);
}
void FinishChams(bool all){
    if(!GcAvailable())return;
    for(auto it=chamsRenderers.begin();it!=chamsRenderers.end();)if(all||it->second.touched!=patchFrame){ReleaseChamsRenderer(it->second);it=chamsRenderers.erase(it);}else ++it;
    for(auto it=chamsChildren.begin();it!=chamsChildren.end();)if(all||it->second.touched!=patchFrame){
        for(auto root:it->second.renderers)api.gcFree(root);api.gcFree(it->second.owner);it=chamsChildren.erase(it);
    }else ++it;
    if(all||chamsRenderers.empty())for(size_t index=0;index<chamsMaterials.size();++index){auto& material=chamsMaterials[index];if(material.root){
        if(UnityAlive(material.object)){void* args[]={reinterpret_cast<void*>(material.object)};Invoke(StaticMethod("UnityEngine","Object","Destroy",1),0,args);}
        api.gcFree(material.root);material={};chamsAttempts[index]=0;
    }}
}
void BeginChams(const Options& o){
    if(chamsCurrentStyle!=o.chamsStyle){FinishChams(true);chamsCurrentStyle=o.chamsStyle;chamsAttempts={};}
    chamsStatus="";
    static unsigned long long fingerprint=0;static ULONGLONG updated=0;
    unsigned long long next=14695981039346656037ull;
    auto hash=[&](unsigned value){next^=value;next*=1099511628211ull;};
    for(int value:{o.chamsStyle,o.chamsOpacity,o.chamsMetallic,o.chamsSmoothness,o.chamsGlow,o.chamsSpeed,o.chamsSaturation,o.chamsBrightness,int(o.chamsRainbow),int(o.chamsPulse)})hash(unsigned(value));
    for(auto& color:o.chamsColors)for(float value:color){unsigned bits=0;memcpy(&bits,&value,4);hash(bits);}
    auto now=GetTickCount64();bool missing=false;for(auto& material:chamsMaterials)missing|=material.object&&material.root==0;
    // Native property updates are bounded even while rainbow/pulse is active.
    if(next==fingerprint&&now-updated<((o.chamsRainbow||o.chamsPulse)?50u:500u)&&!missing)return;
    fingerprint=next;updated=now;
    float time=float(now%3600000)/1000.f;
    for(int i=0;i<6;++i)if(auto material=chamsMaterials[i].object){int scope=i/2,color=scope==0?(i%2):scope+1;auto tint=ChamsTone(o,color,time);
        ChamsColor(material,"_BaseColor",tint);ChamsColor(material,"_Color",tint);ChamsColor(material,"_UnlitColor",tint);
        ImVec4 emission=tint;float intensity=o.chamsStyle==4?float(o.chamsGlow):0;emission.x*=intensity;emission.y*=intensity;emission.z*=intensity;
        ChamsColor(material,"_EmissiveColor",emission);ChamsFloat(material,"_Metallic",o.chamsStyle==2?o.chamsMetallic*.01f:0);
        ChamsFloat(material,"_Smoothness",o.chamsSmoothness*.01f);
    }
}
void ApplyChamsRenderer(uintptr_t renderer,int scope,const Options& o){
    if(!UnityAlive(renderer)||!GcAvailable())return;
    auto existing=chamsRenderers.find(renderer);bool hidden=o.chamsHidden&&scope!=1;
    if(existing!=chamsRenderers.end()){
        auto replacement=reinterpret_cast<uintptr_t>(api.gcTarget(existing->second.replacement));
        auto original=Array(reinterpret_cast<uintptr_t>(api.gcTarget(existing->second.original)),32);
        if(existing->second.hiddenRequested==hidden){
            if(hidden&&original.size()>1)chamsStatus="Hidden pass skipped on multi-material meshes";
            else if(hidden&&Array(replacement,64).size()==original.size())chamsStatus="Hidden pass unavailable; visible material only";
            existing->second.touched=patchFrame;return;
        }
        ReleaseChamsRenderer(existing->second);chamsRenderers.erase(existing);
    }
    auto original=reinterpret_cast<uintptr_t>(ObjectCall(renderer,"get_sharedMaterials"));auto parts=Array(original,32);if(parts.empty()||Read<size_t>(original+0x18)!=parts.size())return;
    auto originalRoot=api.gcNew(reinterpret_cast<void*>(original),false);if(!originalRoot)return;
    auto visible=GetChamsMaterial(scope,false,o);if(!visible){api.gcFree(originalRoot);return;}
    uintptr_t occluded=0;if(hidden){if(parts.size()==1)occluded=GetChamsMaterial(scope,true,o);else chamsStatus="Hidden pass skipped on multi-material meshes";}
    size_t count=parts.size()+(occluded?1:0);auto array=reinterpret_cast<uintptr_t>(api.arrayNew(CachedClass("UnityEngine","Material"),count));if(!array){api.gcFree(originalRoot);return;}
    auto root=api.gcNew(reinterpret_cast<void*>(array),false);if(!root){api.gcFree(originalRoot);return;}
    for(size_t i=0;i<count;++i)Write(array+0x20+i*8,i<parts.size()?visible:occluded);
    ChamsRenderer state{api.gcNew(reinterpret_cast<void*>(renderer),false),originalRoot,root,patchFrame,hidden};
    if(!state.renderer||!state.original||!ReferenceSet(renderer,"set_sharedMaterials",array)){
        if(state.renderer)api.gcFree(state.renderer);if(state.original)api.gcFree(state.original);api.gcFree(root);return;
    }chamsRenderers.emplace(renderer,state);
}
void ApplyChamsChildren(uintptr_t owner,int scope,const Options& o){
    if(!UnityAlive(owner)||!GcAvailable())return;
    auto& cache=chamsChildren[owner];cache.touched=patchFrame;
    if(!cache.owner){
        cache.owner=api.gcNew(reinterpret_cast<void*>(owner),false);if(!cache.owner)return;auto object=reinterpret_cast<uintptr_t>(ObjectCall(owner,"get_gameObject"));
        auto renderer=CachedClass("UnityEngine","Renderer");if(!object||!renderer)return;
        auto type=api.typeObject(api.classType(renderer));bool inactive=false;void* args[]={type,&inactive};
        auto method=TypedMethod(reinterpret_cast<void*>(Ptr(object)),"GetComponentsInChildren",2,"Type");
        for(auto component:Array(reinterpret_cast<uintptr_t>(Call(method,reinterpret_cast<void*>(object),args)),128)){
            if(auto root=api.gcNew(reinterpret_cast<void*>(component),false))cache.renderers.push_back(root);
        }
    }
    for(auto root:cache.renderers)ApplyChamsRenderer(reinterpret_cast<uintptr_t>(api.gcTarget(root)),scope,o);
}

void ApplyWeaponChams(uintptr_t local,const Options& options){
    auto item=Ptr(Ptr(local+0xa0)+0x98);
    auto instance=reinterpret_cast<uintptr_t>(ObjectCall(item,"get_ClientViewmodelInstance"));
    if(UnityAlive(instance)){ApplyChamsChildren(instance,1,options);return;}
    // ItemBase.ViewModel is an asset template. Only live locally initialised instances are modified.
    for(auto viewmodel:FindScene("InventorySystem.Items","ItemViewmodelBase",750)){
        bool isLocal=false;if(!ObjectValue(viewmodel,"get_IsLocal",isLocal)||!isLocal)continue;
        auto object=reinterpret_cast<uintptr_t>(ObjectCall(viewmodel,"get_gameObject"));bool active=false;
        if(object&&ObjectValue(object,"get_activeInHierarchy",active)&&active)ApplyChamsChildren(viewmodel,1,options);
    }
}
