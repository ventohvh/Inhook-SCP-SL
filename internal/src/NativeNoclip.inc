std::atomic<const char*> noclipStatus{""};
GcHandle nativeNoclipRoot=0;bool nativeNoclipOriginal=false;
void RestoreNativeNoclip(){
    if(!nativeNoclipRoot)return;
    auto noclip=reinterpret_cast<uintptr_t>(api.gcTarget(nativeNoclipRoot));
    if(noclip&&UnityAlive(GetField<uintptr_t>(noclip,"_hub")))Set(noclip,"set_IsActive",nativeNoclipOriginal);
    api.gcFree(nativeNoclipRoot);nativeNoclipRoot=0;
}
void NativeNoclip(const Controls& c,uintptr_t local,uintptr_t movement){
    if(!c.noclip||c.freecam||!local||!movement||!GcAvailable()){
        RestoreNativeNoclip();if(!c.options.noclip)noclipStatus="";return;
    }
    auto noclip=reinterpret_cast<uintptr_t>(ObjectCall(movement,"get_Noclip"));
    if(!noclip){RestoreNativeNoclip();noclipStatus="Noclip controller unavailable";return;}
    bool permitted=false;void* args[]={reinterpret_cast<void*>(local)};
    auto method=Method(reinterpret_cast<void*>(Ptr(noclip)),"IsPermitted",1);
    if(!method||!Value(method,nullptr,permitted,args)||!permitted){RestoreNativeNoclip();noclipStatus="Server has not permitted native noclip";return;}
    if(nativeNoclipRoot&&reinterpret_cast<uintptr_t>(api.gcTarget(nativeNoclipRoot))!=noclip)RestoreNativeNoclip();
    if(!nativeNoclipRoot){
        if(!ObjectValue(noclip,"get_IsActive",nativeNoclipOriginal)){noclipStatus="Noclip state unavailable";return;}
        nativeNoclipRoot=api.gcNew(reinterpret_cast<void*>(noclip),false);if(!nativeNoclipRoot)return;
    }
    bool active=false;
    if(!Set(noclip,"set_IsActive",true)||!ObjectValue(noclip,"get_IsActive",active)||!active){RestoreNativeNoclip();noclipStatus="Native noclip activation was rejected";return;}
    noclipStatus="";
}
