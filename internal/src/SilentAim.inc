// Only the firearm constructor is hooked. Deserialization and ordinary look sync stay original.
struct SilentQuaternion {float x=0,y=0,z=0,w=1;};
struct SilentRelativePosition {short x=0,y=0,z=0;unsigned char waypoint=0,outOfRange=0;};
struct SilentShotData {
 SilentRelativePosition ownerPosition;SilentQuaternion ownerRotation;
 bool hasTarget=false;unsigned char padding[7]{};void* target=nullptr;
 SilentRelativePosition targetPosition;double timestamp=0;
};
static_assert(sizeof(SilentShotData)==0x38&&offsetof(SilentShotData,ownerRotation)==8&&offsetof(SilentShotData,target)==0x20&&offsetof(SilentShotData,timestamp)==0x30,"Pinned shot data ABI");
using SilentCtor=void(__fastcall*)(SilentShotData*,void*,const void*);
SilentCtor originalSilentCtor=nullptr;void* silentHookTarget=nullptr;
const void* silentRelativeRotation=nullptr;
std::atomic<const char*> silentAimStatus{""};
struct SilentSelection {GcHandle firearm=0,target=0;Vec3 pointOffset{},originOffset{};DWORD thread=0;ULONGLONG time=0;};
SilentSelection silentSelection;std::atomic<DWORD> silentThread{0};
void ClearSilentSelection(){
 silentThread=0;
 if(api.gcFree){if(silentSelection.firearm)api.gcFree(silentSelection.firearm);if(silentSelection.target)api.gcFree(silentSelection.target);}
 silentSelection={};
}
uintptr_t SilentMovement(uintptr_t hub){auto role=Ptr(Ptr(hub+0x90)+0x90);return role&&IsA(role,"FpcStandardRoleBase")?Ptr(role+0x80):0;}
bool SilentRotation(Vec3 origin,Vec3 target,SilentQuaternion& result){
 Vec3 direction=Add(target,Scale(origin,-1));float length=Distance(origin,target);
 if(!Finite(origin)||!Finite(target)||!std::isfinite(length)||length<.01f)return false;
 float yaw=atan2f(direction.x,direction.z)*.5f,pitch=-asinf(std::clamp(direction.y/length,-1.f,1.f))*.5f;
 result={cosf(yaw)*sinf(pitch),sinf(yaw)*cosf(pitch),-sinf(yaw)*sinf(pitch),cosf(yaw)*cosf(pitch)};return true;
}
bool SilentSelectionFresh(const SilentSelection& selected,ULONGLONG now,DWORD thread){return selected.firearm&&selected.target&&selected.thread==thread&&now>=selected.time&&now-selected.time<=100;}
void CommitSilentShot(SilentShotData& shot,SilentQuaternion rotation,SilentRelativePosition position,void* target){
 shot.ownerRotation=rotation;shot.targetPosition=position;shot.hasTarget=true;
 api.writeBarrier(nullptr,&shot.target,target);
}
void __fastcall HookSilentCtor(SilentShotData* shot,void* firearm,const void* method){
 originalSilentCtor(shot,firearm,method);
 if(!shot||stopped||GetCurrentThreadId()!=silentThread.load()||!SilentSelectionFresh(silentSelection,GetTickCount64(),GetCurrentThreadId()))return;
 auto c=CopyControls();if(!c.aim||c.menu||c.panic||!c.foreground||freecamCapturing)return;
 auto selectedFirearm=api.gcTarget(silentSelection.firearm);if(selectedFirearm!=firearm)return;
 auto target=reinterpret_cast<uintptr_t>(api.gcTarget(silentSelection.target));auto owner=GetField<uintptr_t>(reinterpret_cast<uintptr_t>(firearm),"<Owner>k__BackingField");
 // Owner is inherited from ItemBase. Use the accessor when the backing-field name differs.
 if(!owner)owner=reinterpret_cast<uintptr_t>(ObjectCall(reinterpret_cast<uintptr_t>(firearm),"get_Owner"));
 if(!target||!owner||target==owner||(c.options.aimEnemies&&!Enemy(owner,target)))return;
 auto movement=SilentMovement(target);Vec3 position{},origin{},point{};SilentRelativePosition relativePosition;
 if(!movement||!ObjectValue(movement,"get_Position",position)||!Finite(position)||!ObjectValue(movement,"get_RelativePosition",relativePosition))return;
 auto camera=GetField<uintptr_t>(owner,"PlayerCameraReference");Vec3 ownerPosition{};auto ownerMovement=SilentMovement(owner);
 if(!camera||!ownerMovement||!ObjectValue(ownerMovement,"get_Position",ownerPosition)||!Finite(ownerPosition))return;
 origin=Add(ownerPosition,silentSelection.originOffset);
 point=Add(position,silentSelection.pointOffset);
 auto model=Ptr(movement+0xa0);
 if(model&&IsA(model,"AnimatedCharacterModel")&&boneTransform&&animatorAvatar&&avatarHuman&&transformPosition){
  auto animator=reinterpret_cast<void*>(Ptr(model+0x178));auto avatar=animator?Call(animatorAvatar,animator):nullptr;bool human=false;
  if(avatar&&Value(avatarHuman,avatar,human)&&human){int ids[]={10,9,8,0},bone=ids[std::clamp(c.options.aimBone,0,3)];void* args[]={&bone};auto transform=Call(boneTransform,animator,args);Vec3 world{};
   if(transform&&Value(transformPosition,transform,world)&&Finite(world)&&Distance(world,position)<4)point=world;
  }
 }
 float distance=Distance(origin,point);if(distance<1||distance>c.options.aimDistance)return;
 Vec3 forward{};if(!ObjectValue(camera,"get_forward",forward)||!Finite(forward))return;
 Vec3 direction=Scale(Add(point,Scale(origin,-1)),1/distance);float dot=std::clamp(direction.x*forward.x+direction.y*forward.y+direction.z*forward.z,-1.f,1.f);
 if(acosf(dot)*57.2957795f>c.options.aimFov)return;
 AimCandidate candidate;candidate.hub=target;candidate.point=point;if(c.options.aimVisibility&&!Visible(origin,candidate))return;
 SilentQuaternion world,relative;if(!SilentRotation(origin,point,world))return;
 unsigned char waypoint=shot->ownerPosition.waypoint;void* args[]={&waypoint,&world};
 if(!Value(silentRelativeRotation,nullptr,relative,args))return;
 // Prepare everything first, then commit a coherent direction + backtrack target.
 CommitSilentShot(*shot,relative,relativePosition,reinterpret_cast<void*>(target));
 silentAimStatus="pSilent / shot direction updated";
}
const void* TypedSilentCtor(void* klass,const char* parameter){
 if(!klass||!api.methods||!api.methodName||!api.paramCount||!api.param||!api.typeClass)return nullptr;
 void* iterator=nullptr;while(auto m=api.methods(klass,&iterator)){
  if(strcmp(api.methodName(m),".ctor")||api.paramCount(m)!=1)continue;
  auto type=api.typeClass(api.param(m,0));if(type&&!strcmp(api.name(type),parameter))return m;
 }return nullptr;
}
bool EnsureSilentAim(){
 if(silentHookTarget)return true;
 if(!GcAvailable()||!api.writeBarrier){silentAimStatus="pSilent unavailable: GC API";return false;}
 auto klass=CachedClass("InventorySystem.Items.Firearms.Modules.Misc","ShotBacktrackData");auto ctor=TypedSilentCtor(klass,"Firearm");
 silentRelativeRotation=StaticMethod("RelativePositioning","WaypointBase","GetRelativeRotation",2);
 if(!ctor||!silentRelativeRotation){silentAimStatus="pSilent unavailable: shot methods";return false;}
 auto target=reinterpret_cast<void*>(Ptr(reinterpret_cast<uintptr_t>(ctor)));
 // The module SHA-256 is checked by Start; also verify the typed overload points to this build's body.
 if(target!=reinterpret_cast<void*>(base+0xb1ce90)){silentAimStatus="pSilent unavailable: constructor ABI mismatch";return false;}
 if(MH_CreateHook(target,reinterpret_cast<void*>(&HookSilentCtor),reinterpret_cast<void**>(&originalSilentCtor))!=MH_OK){silentAimStatus="pSilent unavailable: hook creation";return false;}
 if(MH_EnableHook(target)!=MH_OK){MH_RemoveHook(target);silentAimStatus="pSilent unavailable: hook enable";return false;}
 silentHookTarget=target;silentAimStatus="pSilent / ready";return true;
}
bool SelectSilentTarget(uintptr_t local,const AimCandidate& target,Vec3 origin){
 if(!EnsureSilentAim())return false;
 auto firearm=Ptr(Ptr(local+0xa0)+0x98);if(!firearm||!IsA(firearm,"Firearm"))return false;
 auto movement=SilentMovement(target.hub);Vec3 position{};if(!movement||!ObjectValue(movement,"get_Position",position)||!Finite(position))return false;
 Vec3 ownerPosition{};auto ownerMovement=SilentMovement(local);if(!ownerMovement||!ObjectValue(ownerMovement,"get_Position",ownerPosition)||!Finite(ownerPosition)||!Finite(origin))return false;
 SilentSelection selection;selection.originOffset=Add(origin,Scale(ownerPosition,-1));selection.firearm=api.gcNew(reinterpret_cast<void*>(firearm),false);selection.target=api.gcNew(reinterpret_cast<void*>(target.hub),false);
 if(!selection.firearm||!selection.target){if(selection.firearm)api.gcFree(selection.firearm);if(selection.target)api.gcFree(selection.target);return false;}
 selection.pointOffset=Add(target.point,Scale(position,-1));selection.time=GetTickCount64();selection.thread=GetCurrentThreadId();silentSelection=selection;silentThread=selection.thread;return true;
}
