#include "GameOverlay.h"
#include "Resources.h"
#include "LootIcons.h"
#include "Runtime.h"
#include "../gui/gui.h"
#include "../gui/DemoOverlays.h"
#include <ostream>
#include "MinHook.h"
#include <windows.h>
#include <bcrypt.h>
#include <array>
#include <atomic>
#include <cmath>
#include <fstream>
#include <mutex>
#include <memory>
#include <string>
#include <vector>
#include <filesystem>
#include <algorithm>
#include <map>
#include <tuple>
#include <cstring>

namespace scp { namespace {
struct Vec3 { float x,y,z; };
struct Point { ImVec2 xy{}; bool valid=false; };
struct Entity { std::string name,role; float distance=0,hp=0,maxHp=0;bool healthKnown=false; Point feet,head;ImVec2 boxMin{},boxMax{};bool boxValid=false; std::array<Point,19> bones; };
struct RosterPlayer {
    std::string name,role,watching;
    unsigned netId=0,targetId=0;
    bool local=false,spectator=false,overwatch=false,watchingLocal=false,hasDistance=false;
    float distance=0,hp=0,maxHp=0;bool healthKnown=false;
};
struct Marker {std::string label;Point point;float distance=0;ImU32 color=0;bool priority=false,showDistance=true;float limit=0;int itemId=-1;};
struct Snapshot { std::vector<Marker> markers;std::vector<std::string> timers;float cameraFov=70;int width=0,height=0;std::string aimTarget;Point aimPoint; std::vector<Entity> entities; std::vector<RosterPlayer> roster; ULONGLONG time=0; bool ready=false,rosterReady=false; };


std::mutex dataMutex;
Snapshot snapshot;
Snapshot CopySnapshot(){std::lock_guard<std::mutex> guard(dataMutex);return snapshot;}
std::atomic<const char*> status{"Preview: game module not loaded"};
std::atomic<bool> stopped{false}, wantBones{true};
std::atomic<int> distanceLimit{200};
std::atomic<unsigned long long> updateCount{0};
uintptr_t base=0;
void* updateTarget=nullptr;
using Update=void(__fastcall*)(void*,void*);
Update originalUpdate=nullptr;

// Every game offset below belongs to the SHA-256 verified build in esp/offsets.json.
template<class T> T Read(uintptr_t address) {
    T result{};
    if(address<0x10000 || address>0x7fffffffffffULL-sizeof(T)) return result;
    __try { memcpy(&result,reinterpret_cast<void*>(address),sizeof(T)); }
    __except(EXCEPTION_EXECUTE_HANDLER) { result={}; }
    return result;
}
uintptr_t Ptr(uintptr_t address) { return Read<uintptr_t>(address); }
bool Finite(Vec3 v) { return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z)&&fabsf(v.x)<1e6f&&fabsf(v.y)<1e6f&&fabsf(v.z)<1e6f; }
bool Verify(HMODULE module) {
    wchar_t path[32768]{};
    if(!GetModuleFileNameW(module,path,32768)) return false;
    BCRYPT_ALG_HANDLE alg=nullptr; BCRYPT_HASH_HANDLE hash=nullptr;
    if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0) return false;
    bool ok=BCryptCreateHash(alg,&hash,nullptr,0,nullptr,0,0)>=0;
    std::ifstream file(std::filesystem::path(path),std::ios::binary);
    std::array<unsigned char,65536> buffer{};
    if(!file) ok=false;
    while(ok&&file) {
        file.read(reinterpret_cast<char*>(buffer.data()),buffer.size());
        if(file.gcount()&&BCryptHashData(hash,buffer.data(),ULONG(file.gcount()),0)<0) ok=false;
    }
    if(file.bad()) ok=false;
    unsigned char digest[32]{};
    if(ok) ok=BCryptFinishHash(hash,digest,32,0)>=0;
    if(hash) BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(alg,0);
    // Compare the hexadecimal spelling to avoid a hand-transcribed byte profile.
    const char* expectedHex="4fb771399fcb2211365eeeaeea0efd4d22761e679901cb2b96d37251b49effba";
    char hex[65]{}; for(int i=0;i<32;++i) sprintf_s(hex+2*i,3,"%02x",digest[i]);
    return ok&&std::string(hex)==expectedHex;
}
using GcHandle=uintptr_t;
static_assert(sizeof(GcHandle)==8,"This Unity build uses pointer-sized GC handles");
struct Api {
    void* (*domain)();
    const void** (*assemblies)(void*,size_t*);
    void* (*image)(const void*);
    void* (*klass)(void*,const char*,const char*);
    const void* (*method)(void*,const char*,int);
    void* (*invoke)(const void*,void*,void**,void**);
    void* (*unbox)(void*);
    void* (*parent)(void*);
    const char* (*name)(void*);
    void* (*attach)(void*);
    void (*detach)(void*);
    const void* (*classType)(void*);
    void* (*typeObject)(const void*);
    const void* (*field)(void*,const char*);
    int (*fieldOffset)(const void*);
    void (*staticGet)(const void*,void*);
    const void* (*fields)(void*,void**);
    const char* (*fieldName)(const void*);
    const void* (*fieldType)(const void*);
    void* (*typeClass)(const void*);
    void (*writeBarrier)(void*,void**,void*);
    GcHandle (*gcNew)(void*,bool);
    void* (*gcTarget)(GcHandle);
    void (*gcFree)(GcHandle);
    const void* (*methods)(void*,void**);
    const char* (*methodName)(const void*);
    unsigned (*paramCount)(const void*);
    const void* (*param)(const void*,unsigned);
    void* (*objectNew)(void*);void* (*arrayNew)(void*,size_t);void* (*stringNew)(const char*);
} api{};
struct Controls { Options options;bool noclip=false,thirdPerson=false,menu=false,foreground=false,panic=false,esp=true,bones=true,aim=false,trigger=false,freecam=false,bhop=false;float mouseX=0,mouseY=0;unsigned long long sequence=0;bool forward=false,back=false,left=false,right=false,up=false,down=false,fast=false;};
std::mutex controlsMutex;Controls controls;
Controls CopyControls(){std::lock_guard<std::mutex> guard(controlsMutex);return controls;}
std::atomic<bool> panicHidden{false},freecamCapturing{false},restoreRequested{false};
std::atomic<long> rawMouseX{0},rawMouseY{0};
template<class T> bool Export(HMODULE m,T& target,const char* name) { target=reinterpret_cast<T>(GetProcAddress(m,name)); return target!=nullptr; }
void* Class(const char* ns,const char* name) {
    size_t count=0; auto assemblies=api.assemblies(api.domain(),&count);
    for(size_t i=0;assemblies&&i<count;++i) if(auto c=api.klass(api.image(assemblies[i]),ns,name))return c;
    return nullptr;
}
const void *cameraMain=nullptr,*worldToScreen=nullptr,*pixelWidth=nullptr,*pixelHeight=nullptr,*cameraTransform=nullptr;
const void *transformPosition=nullptr,*boneTransform=nullptr,*animatorAvatar=nullptr,*avatarHuman=nullptr;
void* Call(const void* method,void* object=nullptr,void** args=nullptr) {
    if(!method)return nullptr;
    void* exception=nullptr; auto result=api.invoke(method,object,args,&exception);
    return exception?nullptr:result;
}
template<class T> bool Value(const void* method,void* object,T& result,void** args=nullptr) {
    auto boxed=Call(method,object,args); if(!boxed)return false;
    auto data=api.unbox(boxed); if(!data)return false;
    result=Read<T>(reinterpret_cast<uintptr_t>(data)); return true;
}
bool IsA(uintptr_t object,const char* name) {
    for(auto c=reinterpret_cast<void*>(Ptr(object));c;c=api.parent(c))if(strcmp(api.name(c),name)==0)return true;
    return false;
}
std::string Text(uintptr_t str) {
    int length=Read<int>(str+0x10); if(!str||length<=0||length>128)return {};
    wchar_t chars[129]{};
    for(int i=0;i<length;++i){auto c=Read<wchar_t>(str+0x14+i*2);chars[i]=c<32?L' ':c;}
    char utf8[513]{};int n=WideCharToMultiByte(CP_UTF8,0,chars,length,utf8,512,nullptr,nullptr);
    return n>0?std::string(utf8,n):std::string{};
}
const char* RoleName(int id) {
    static const char* roles[]={"Scp173","ClassD","Spectator","Scp106","NtfSpecialist","Scp049","Scientist","Scp079","ChaosConscript","Scp096","Scp0492","NtfSergeant","NtfCaptain","NtfPrivate","Tutorial","FacilityGuard","Scp939","CustomRole","ChaosRifleman","ChaosMarauder","ChaosRepressor","Overwatch","Filmmaker","Scp3114","Destroyed","Flamingo","AlphaFlamingo","ZombieFlamingo","NtfFlamingo","ChaosFlamingo"};
    return id>=0&&id<30?roles[id]:"Unknown";
}
Point ScreenPoint(Vec3 projected,int width,int height){
    if(width<=0||height<=0||!Finite(projected)||projected.z<=.05f)return {};
    ImVec2 point{projected.x/width,1.f-projected.y/height};
    return std::isfinite(point.x)&&std::isfinite(point.y)?Point{point,true}:Point{};
}
Point Project(void* camera,Vec3 v,int width,int height) {
    if(!camera||width<=0||height<=0||!Finite(v))return {};
    Vec3 out{};void* args[]={&v};if(!Value(worldToScreen,camera,out,args))return {};
    return ScreenPoint(out,width,height);
}
void ResolveWatching(std::vector<RosterPlayer>& roster) {
    for(auto& player:roster) {
        player.watching.clear();player.watchingLocal=false;
        if(!player.spectator)continue;
        if(!player.targetId){player.watching="Unavailable";continue;}
        auto target=std::find_if(roster.begin(),roster.end(),[&](const RosterPlayer& p){return p.netId&&p.netId==player.targetId;});
        if(target==roster.end()){player.watching="ID "+std::to_string(player.targetId)+" (unavailable)";continue;}
        player.watching=target->name;player.watchingLocal=target->local;
    }
}
#include "GameLabels.inc"
#include "GameFeatures.inc"
bool ProjectionReady(){return cameraMain&&worldToScreen&&pixelWidth&&pixelHeight&&cameraTransform&&transformPosition;}
bool BonesReady(){return boneTransform&&animatorAvatar&&avatarHuman&&transformPosition;}
const char* ProjectionFailure(){
    if(!cameraMain)return "ESP unavailable: Camera.get_main";
    if(!worldToScreen)return "ESP unavailable: Camera.WorldToScreenPoint";
    if(!pixelWidth)return "ESP unavailable: Camera.get_pixelWidth";
    if(!pixelHeight)return "ESP unavailable: Camera.get_pixelHeight";
    if(!cameraTransform)return "ESP unavailable: Component.get_transform";
    if(!transformPosition)return "ESP unavailable: Transform.get_position";
    return nullptr;
}
void Collect() {
    ClearSilentSelection();
    Snapshot next; next.time=GetTickCount64();auto command=CopyControls();++patchFrame;BeginChams(command.options);
    auto fields=Ptr(Ptr(base+66240304)+184);
    if(!fields){freeLock=false;freecamCapturing=false;ReleaseClick();FinishPatches();return;}
    auto local=Ptr(fields+0x38),hubs=Ptr(fields+0x18);
    auto localRole=Ptr(Ptr(local+0x90)+0x90);
    auto localMovement=localRole&&IsA(localRole,"FpcStandardRoleBase")?Ptr(localRole+0x80):0;
    CaptureGamePreview(localMovement,command);
    NativeNoclip(command,local,localMovement);
    VisualFeatures(command,local,localRole);WeaponFeatures(command,local,next);
    if(command.panic){RestoreNativeNoclip();RestoreCameraModel();freeLock=false;freecamCapturing=false;freeWasActive=false;ReleaseClick();FinishPatches();std::lock_guard<std::mutex> guard(dataMutex);snapshot=std::move(next);return;}
    if(!hubs){freeLock=false;freecamCapturing=false;ReleaseClick();FinishPatches();return;}
    auto slots=Ptr(hubs+0x18);int last=Read<int>(hubs+0x24);
    auto capacity=Ptr(slots+0x18);
    if(last<0||last>1024||(last&&(!slots||capacity<static_cast<size_t>(last)||capacity>16384))){ReleaseClick();freeLock=false;freecamCapturing=false;FinishPatches(true);return;}
    next.rosterReady=true;
    auto camFields=Ptr(Ptr(base+66236624)+184);
    auto camera=Call(cameraMain);
    int width=0,height=0; Vec3 origin{};
    auto tr=camera?Call(cameraTransform,camera):nullptr;
    float delta=1.f/60;Value(StaticMethod("UnityEngine","Time","get_unscaledDeltaTime"),nullptr,delta);
    if(tr&&localMovement){MoveFreecam(command,localMovement,reinterpret_cast<uintptr_t>(tr),delta);Value(transformPosition,tr,origin);}
    else{freeLock=false;freecamCapturing=false;freeWasActive=false;}
    Vec3 actionOrigin=origin;
    CameraAndModel(command,local,localMovement,reinterpret_cast<uintptr_t>(tr));
    ObjectValue(reinterpret_cast<uintptr_t>(camera),"get_fieldOfView",next.cameraFov);
    Vec3 cameraRight{1,0,0};ObjectValue(reinterpret_cast<uintptr_t>(tr),"get_right",cameraRight);
    std::vector<AimCandidate> candidates;colliderOwners.clear();
    next.ready=ProjectionReady()&&camFields&&Read<bool>(camFields+0x10)&&camera&&tr&&Value(pixelWidth,camera,width)&&Value(pixelHeight,camera,height)&&width>0&&height>0&&Value(transformPosition,tr,origin)&&Finite(origin);
    next.width=width;next.height=height;
    for(int i=0;i<last;++i) {
        auto entry=slots+0x20+i*16;auto hub=Ptr(entry+8);
        if(Read<int>(entry)<0||!hub)continue;
        auto role=Ptr(Ptr(hub+0x90)+0x90);
        RosterPlayer player;player.local=hub==local;
        player.netId=Read<unsigned>(Ptr(hub+0x80)+0x30);
        player.name=Text(Ptr(Ptr(hub+0xc0)+0xa0));
        if(player.name.empty())player.name="Player "+std::to_string(player.netId);
        player.role=role?api.name(reinterpret_cast<void*>(Ptr(role))):"Unknown";
        if(player.role=="HumanRole")player.role=RoleName(Read<signed char>(role+0xd8));
        else if(player.role.size()>4&&player.role.substr(player.role.size()-4)=="Role")player.role.resize(player.role.size()-4);
        player.spectator=role&&IsA(role,"SpectatorRole");
        player.overwatch=player.role=="Overwatch";
        if(command.options.health||command.options.healthBar)player.healthKnown=Health(hub,local,player.hp,player.maxHp);
        if(player.spectator)player.targetId=Read<unsigned>(role+0x90);
        bool fpc=role&&IsA(role,"FpcStandardRoleBase");
        auto movement=fpc?Ptr(role+0x80):0;
        Vec3 pos=Read<Vec3>(movement+0xe4);
        bool positioned=movement&&Ptr(movement+0xc0)==hub&&Finite(pos);
        if(next.ready&&positioned){
            player.distance=sqrtf((pos.x-origin.x)*(pos.x-origin.x)+(pos.y-origin.y)*(pos.y-origin.y)+(pos.z-origin.z)*(pos.z-origin.z));
            player.hasDistance=std::isfinite(player.distance)&&player.distance<10000;
        }
        if(command.options.chamsPlayers&&!player.local&&!player.spectator&&player.hasDistance&&player.distance<=command.options.chamsDistance&&(!command.options.chamsEnemies||Enemy(local,hub)))
            for(auto renderer:Array(GetField<uintptr_t>(Ptr(movement+0xa0),"_renderers"),128))ApplyChamsRenderer(renderer,0,command.options);
        next.roster.push_back(player);
        if(!player.local&&positioned&&next.ready&&(!player.healthKnown||player.hp>0)&&(command.aim||command.trigger)){
            auto model=Ptr(movement+0xa0);RegisterHitboxes(model,hub);
            Vec3 target{pos.x,pos.y+(command.options.aimBone==0?1.65f:command.options.aimBone==1?1.45f:command.options.aimBone==2?1.1f:.85f),pos.z};
            if(model&&IsA(model,"AnimatedCharacterModel")&&BonesReady()){
                auto animator=reinterpret_cast<void*>(Ptr(model+0x178));auto avatar=animator?Call(animatorAvatar,animator):nullptr;bool human=false;
                if(avatar&&Value(avatarHuman,avatar,human)&&human){int ids[]={10,9,8,0};int bone=ids[std::clamp(command.options.aimBone,0,3)];void* args[]={&bone};auto boneObject=Call(boneTransform,animator,args);Vec3 world{};
                    if(boneObject&&Value(transformPosition,boneObject,world)&&Finite(world))target=world;}
            }
            candidates.push_back({hub,target,player.netId,player.name});
        }
        if(player.local||!next.ready||!player.hasDistance||player.distance<=1||player.distance>distanceLimit)continue;
        Entity entity;entity.distance=player.distance;entity.role=player.role;entity.name=player.name;entity.healthKnown=player.healthKnown;entity.hp=player.hp;entity.maxHp=player.maxHp;
        std::array<Vec3,19> worldBones{};std::array<bool,19> validBones{};
        if(BonesReady()) {
            auto model=Ptr(movement+0xa0);
            if(model&&IsA(model,"AnimatedCharacterModel")) {
                auto animator=reinterpret_cast<void*>(Ptr(model+0x178));bool human=false;
                auto avatar=animator?Call(animatorAvatar,animator):nullptr;
                if(avatar&&Value(avatarHuman,avatar,human)&&human)for(int bone=0;bone<19;++bone) {
                    if(!wantBones&&bone!=5&&bone!=6&&bone!=10&&bone!=11&&bone!=12)continue;
                    void* args[]={&bone};auto transform=Call(boneTransform,animator,args);Vec3 world{};
                    if(transform&&Value(transformPosition,transform,world)&&Finite(world)&&Distance(world,pos)<4){
                        worldBones[bone]=world;validBones[bone]=true;
                        if(wantBones)entity.bones[bone]=Project(camera,world,width,height);
                    }
                }
            }
        }
        // Humans use their actual animated head/feet; raised hands and gun meshes cannot enlarge the box.
        if(validBones[10]&&(validBones[5]||validBones[6])){
            Vec3 feet=validBones[5]&&validBones[6]?Scale(Add(worldBones[5],worldBones[6]),.5f):validBones[5]?worldBones[5]:worldBones[6];
            if(validBones[5]&&validBones[6])feet.y=std::min(worldBones[5].y,worldBones[6].y);
            float bodyHeight=worldBones[10].y-feet.y;
            if(bodyHeight>.3f&&bodyHeight<3.5f){
                Vec3 top=worldBones[10],bottom=feet;top.y+=bodyHeight*.07f;bottom.y-=bodyHeight*.035f;
                float radius=bodyHeight*.17f;
                if(validBones[11]&&validBones[12])radius=std::clamp(Distance(worldBones[11],worldBones[12])*.5f+bodyHeight*.06f,bodyHeight*.13f,bodyHeight*.24f);
                entity.boxValid=ProjectBody(camera,top,bottom,radius,cameraRight,width,height,entity.boxMin,entity.boxMax);
            }
        }
        if(!entity.boxValid){WorldBounds bounds{};if(PlayerBounds(movement,pos,bounds)){
            auto top=bounds.center,bottom=bounds.center;top.y+=bounds.extents.y;bottom.y-=bounds.extents.y;
            entity.boxValid=ProjectBody(camera,top,bottom,std::max(bounds.extents.x,bounds.extents.z),cameraRight,width,height,entity.boxMin,entity.boxMax);
        }}
        next.entities.push_back(std::move(entity));
    }
    if(command.options.chamsWeapon&&!command.panic&&local)ApplyWeaponChams(local,command.options);
    if(next.ready){CollectWorld(next,command,camera,origin,local);AimAndMovement(command,local,localMovement,reinterpret_cast<uintptr_t>(tr),camera,actionOrigin,candidates,next,delta);}
    else ReleaseClick();
    FinishPatches();
    ResolveWatching(next.roster);
    std::stable_sort(next.roster.begin(),next.roster.end(),[](const RosterPlayer& a,const RosterPlayer& b){
        if(a.local!=b.local)return a.local;
        if(a.spectator!=b.spectator)return !a.spectator;
        return a.name<b.name;
    });
    std::lock_guard<std::mutex> guard(dataMutex);snapshot=std::move(next);
}
// Unity API calls run only from the game's main-thread LateUpdate, never from Present.
void __fastcall OnUpdate(void* self,void* method) {
    // Undo our last frame's local transform before the game's follow/bob camera reads it.
    RestoreFrameCamera();
    originalUpdate(self,method);
    if(restoreRequested.exchange(false))try{RestoreFeatures();}catch(...){}
    if(stopped)return;
    ++updateCount;
    try { Collect(); } catch(...) {status="Snapshot failed; waiting for next update";ReleaseClick();FinishPatches(true);}
}
struct BindState { int key=-1,mode=-1; bool latched=false; } espBind,boneBind;
bool Active(const Bind& bind,BindState& state,bool menu) {
    if(state.key!=bind.key||state.mode!=bind.mode){state={bind.key,bind.mode,false};}
    if(bind.mode==0)return true;
    if(bind.key<ImGuiKey_NamedKey_BEGIN||bind.key>=ImGuiKey_NamedKey_END)return false;
    auto key=static_cast<ImGuiKey>(bind.key);
    if(bind.mode==2){if(!menu&&ImGui::IsKeyPressed(key,false))state.latched=!state.latched;return state.latched;}
    bool down=!menu&&ImGui::IsKeyDown(key);return bind.mode==3?!down:down;
}
ImU32 Tint(const std::string& role,const Options& options) {
    if(!options.roleColors)return ImGui::ColorConvertFloat4ToU32({options.color[0],options.color[1],options.color[2],options.color[3]});
    int group=role.rfind("Scp",0)==0?0:role.rfind("Ntf",0)==0||role=="FacilityGuard"?1:role.rfind("Chaos",0)==0?2:role=="ClassD"?3:role=="Scientist"?4:5;
    return options.roleTints[group];
}
bool RosterFresh(const Snapshot& frame){return frame.rosterReady&&GetTickCount64()-frame.time<500;}
bool InGame(const RosterPlayer& p){return !p.spectator&&p.role!="Unknown"&&p.role!="None"&&p.role!="Destroyed";}
bool Matches(const RosterPlayer& p,int category){
    return category==0||(category==1&&InGame(p))||(category==2&&p.spectator)||(category==3&&p.watchingLocal);
}
void DrawRoster(const Snapshot& frame,float height) {
    if(!RosterFresh(frame)){ImGui::TextDisabled("No players");return;}
    static ImGuiTextFilter filter;static int category=0;
    filter.Draw("##player-search",ImGui::GetContentRegionAvail().x*.57f);
    ImGui::SameLine();ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
    ImGui::Combo("##roster-category",&category,"All players\0In game\0Spectators\0Watching you\0");
    ImGui::BeginChild("player-cards",{0,height},0,ImGuiWindowFlags_NoBackground);
    auto* dl=ImGui::GetWindowDrawList();float fontSize=ImGui::GetFontSize(),rowHeight=fontSize*3.8f;int shown=0;
    auto rosterOptions=gui::EspOptions();
    for(auto& p:frame.roster){
        std::string searchable=p.name+" "+p.role+" "+p.watching;
        if(!Matches(p,category)||!filter.PassFilter(searchable.c_str()))continue;
        ++shown;auto pos=ImGui::GetCursorScreenPos();float width=ImGui::GetContentRegionAvail().x;
        ImGui::PushID(int(p.netId));ImGui::InvisibleButton("row",{width,rowHeight});ImGui::PopID();
        dl->AddRectFilled(pos,{pos.x+width,pos.y+rowHeight-5},IM_COL32(8,13,20,245),5);
        auto tint=Tint(p.role,rosterOptions);dl->AddCircleFilled({pos.x+13,pos.y+fontSize+1},3,tint);
        dl->AddText({pos.x+25,pos.y+6},IM_COL32(225,233,241,255),p.name.c_str());
        std::string detail=PrettyRole(p.role);
        if(p.local)detail+="  /  You";
        else if(p.watchingLocal)detail+="  /  Watching you";
        else if(p.spectator&&p.targetId)detail+="  /  "+p.watching;
        dl->AddText({pos.x+25,pos.y+fontSize+10},tint,detail.c_str());
        std::string info;if(p.hasDistance&&!p.local)info=Number(p.distance)+" m";
        if(p.healthKnown){if(!info.empty())info+="  ";info+=Number(p.hp)+" HP";}
        auto textWidth=ImGui::CalcTextSize(info.c_str()).x;
        dl->AddText({pos.x+width-textWidth-12,pos.y+6},IM_COL32(145,160,177,255),info.c_str());
    }
    if(!shown)ImGui::TextDisabled("No matching players");ImGui::EndChild();
}
void Label(ImDrawList* dl,ImVec2 pos,const std::string& text,ImU32 color,float size=14,bool background=false) {
    auto font=ImGui::GetFont();auto dimensions=font->CalcTextSizeA(size,10000,0,text.c_str());pos.x-=dimensions.x/2;
    if(background)dl->AddRectFilled({pos.x-4,pos.y-2},{pos.x+dimensions.x+4,pos.y+dimensions.y+2},IM_COL32(5,9,15,175),3);
    dl->AddText(font,size,{pos.x+1,pos.y+1},IM_COL32(0,0,0,220),text.c_str());dl->AddText(font,size,pos,color,text.c_str());
}
ImVec2 PlayerLabelPosition(int anchor,const std::string& value,float left,float top,float right,float bottom,float fontSize){
    float width=ImGui::GetFont()->CalcTextSizeA(fontSize,10000,0,value.c_str()).x;
    if(anchor==2)return {left-width*.5f-11,(top+bottom-fontSize)*.5f};
    if(anchor==3)return {right+width*.5f+11,(top+bottom-fontSize)*.5f};
    return {(left+right)*.5f,anchor==0?top-fontSize-5:bottom+5};
}
} // namespace
#include "EspPreview.inc"
const char* Status(){return status;}
const char* NoclipStatus(){return noclipStatus.load();}
const char* AimStatus(){return silentAimStatus.load();}
const char* CameraStatus(){return cameraModelStatus.load();}
const char* ChamsStatus(){return chamsStatus.load();}
std::string DataStatus(){
    auto frame=CopySnapshot();char text[192]{};
    if(!frame.time)sprintf_s(text,"Updates: %llu | no player snapshot",updateCount.load());
    else sprintf_s(text,"Updates: %llu | players: %zu | camera: %s | age: %llu ms",updateCount.load(),frame.roster.size(),frame.ready?"ready":"unavailable",GetTickCount64()-frame.time);
    return text;
}
void RenderPlayerList(float height){DrawRoster(CopySnapshot(),height);}
void Start() {
    auto module=GetModuleHandleW(L"GameAssembly.dll");if(!module)return;
    if(!Verify(module)){status="Unsupported GameAssembly.dll: SHA-256 mismatch";return;}
    base=reinterpret_cast<uintptr_t>(module);
    bool ok=true;
#define LOAD(member,name) ok=Export(module,api.member,"il2cpp_" name)&&ok
    LOAD(domain,"domain_get");LOAD(assemblies,"domain_get_assemblies");LOAD(image,"assembly_get_image");
    LOAD(klass,"class_from_name");LOAD(method,"class_get_method_from_name");LOAD(invoke,"runtime_invoke");
    LOAD(unbox,"object_unbox");LOAD(parent,"class_get_parent");LOAD(name,"class_get_name");
    LOAD(objectNew,"object_new");LOAD(arrayNew,"array_new");LOAD(stringNew,"string_new");
    LOAD(attach,"thread_attach");LOAD(detach,"thread_detach");
#undef LOAD
    if(!ok||!api.domain()){status="IL2CPP API unavailable";return;}
    auto thread=api.attach(api.domain());if(!thread){status="IL2CPP thread attach failed";return;}
    auto camera=Class("UnityEngine","Camera"),animator=Class("UnityEngine","Animator"),transform=Class("UnityEngine","Transform"),component=Class("UnityEngine","Component"),avatar=Class("UnityEngine","Avatar");
    if(camera){
        cameraMain=api.method(camera,"get_main",0);worldToScreen=api.method(camera,"WorldToScreenPoint",1);
        pixelWidth=api.method(camera,"get_pixelWidth",0);pixelHeight=api.method(camera,"get_pixelHeight",0);
    }
    if(component)cameraTransform=api.method(component,"get_transform",0);
    if(transform)transformPosition=api.method(transform,"get_position",0);
    if(animator){boneTransform=api.method(animator,"GetBoneTransform",1);animatorAvatar=api.method(animator,"get_avatar",0);}
    if(avatar)avatarHuman=api.method(avatar,"get_isHuman",0);
    Export(module,api.classType,"il2cpp_class_get_type");Export(module,api.typeObject,"il2cpp_type_get_object");
    Export(module,api.field,"il2cpp_class_get_field_from_name");Export(module,api.fieldOffset,"il2cpp_field_get_offset");
    Export(module,api.staticGet,"il2cpp_field_static_get_value");Export(module,api.fields,"il2cpp_class_get_fields");
    Export(module,api.fieldName,"il2cpp_field_get_name");Export(module,api.fieldType,"il2cpp_field_get_type");
    Export(module,api.typeClass,"il2cpp_class_from_type");
    Export(module,api.methods,"il2cpp_class_get_methods");Export(module,api.methodName,"il2cpp_method_get_name");
    Export(module,api.paramCount,"il2cpp_method_get_param_count");Export(module,api.param,"il2cpp_method_get_param");
    Export(module,api.writeBarrier,"il2cpp_gc_wbarrier_set_field");
    Export(module,api.gcNew,"il2cpp_gchandle_new");Export(module,api.gcTarget,"il2cpp_gchandle_get_target");Export(module,api.gcFree,"il2cpp_gchandle_free");
    api.detach(thread);
    // Missing camera/bone methods must never prevent collection of the player roster.
    updateTarget=reinterpret_cast<void*>(base+0x8484b0);
    auto mh=MH_Initialize();
    if((mh!=MH_OK&&mh!=MH_ERROR_ALREADY_INITIALIZED)||MH_CreateHook(updateTarget,reinterpret_cast<void*>(&OnUpdate),reinterpret_cast<void**>(&originalUpdate))!=MH_OK){status="Main-thread hook failed";return;}
    if(MH_EnableHook(updateTarget)!=MH_OK){MH_RemoveHook(updateTarget);updateTarget=nullptr;status="Main-thread hook enable failed";return;}
    status=ProjectionFailure()?ProjectionFailure():!BonesReady()?"Internal ESP / player list ready; skeleton API unavailable":"Internal DX11 / Unity main-thread sampling";
}
void Stop(){stopped=true;freeLock=false;freecamCapturing=false;ReleaseClick();restoreRequested=true;}
bool Panic(){return panicHidden;}
bool FreecamInput(){return freecamCapturing;}
void HandleRawInput(LPARAM data){
    if(!freecamCapturing)return;UINT size=sizeof(RAWINPUT);RAWINPUT input{};
    if(GetRawInputData(reinterpret_cast<HRAWINPUT>(data),RID_INPUT,&input,&size,sizeof(RAWINPUTHEADER))==UINT(-1))return;
    if(input.header.dwType==RIM_TYPEMOUSE&&!(input.data.mouse.usFlags&MOUSE_MOVE_ABSOLUTE)){rawMouseX+=input.data.mouse.lLastX;rawMouseY+=input.data.mouse.lLastY;}
}
void UpdateControls(const Options& o,bool menu,bool foreground){
    static BindState aimState,triggerState,freeState,bhopState,thirdState,noclipState;static unsigned long long sequence=0;
    if(foreground&&o.panicKey>=ImGuiKey_NamedKey_BEGIN&&o.panicKey<ImGuiKey_NamedKey_END&&ImGui::IsKeyPressed(static_cast<ImGuiKey>(o.panicKey),false))panicHidden=!panicHidden.load();
    Controls c;c.options=o;c.menu=menu;c.foreground=foreground;c.panic=panicHidden;c.sequence=++sequence;
    c.noclip=!c.panic&&!menu&&foreground&&o.noclip&&Active(o.noclipBind,noclipState,menu);
    c.thirdPerson=!c.panic&&o.thirdPerson&&Active(o.thirdPersonBind,thirdState,menu);
    c.esp=!c.panic&&o.enabled&&Active(o.esp,espBind,menu);
    c.bones=!c.panic&&o.skeleton&&Active(o.bones,boneBind,menu);
    c.aim=!c.panic&&!menu&&foreground&&o.aim&&Active(o.aimBind,aimState,menu);
    c.trigger=!c.panic&&!menu&&foreground&&o.trigger&&Active(o.triggerBind,triggerState,menu);
    c.freecam=!c.panic&&!menu&&foreground&&o.freecam&&Active(o.freecamBind,freeState,menu);
    c.bhop=!c.panic&&!menu&&foreground&&o.bunnyhop&&Active(o.bhopBind,bhopState,menu);
    c.forward=ImGui::IsKeyDown(ImGuiKey_W);c.back=ImGui::IsKeyDown(ImGuiKey_S);c.left=ImGui::IsKeyDown(ImGuiKey_A);c.right=ImGui::IsKeyDown(ImGuiKey_D);
    c.up=ImGui::IsKeyDown(ImGuiKey_Space);c.down=ImGui::IsKeyDown(ImGuiKey_LeftCtrl);c.fast=ImGui::IsKeyDown(ImGuiKey_LeftShift);
    c.mouseX=ImGui::GetIO().MouseDelta.x;c.mouseY=ImGui::GetIO().MouseDelta.y;
    wantBones=c.esp&&c.bones;distanceLimit=std::clamp(o.maxDistance,1,10000);
    if(c.panic||menu||!foreground){ReleaseClick();freeLock=false;freecamCapturing=false;}
    std::lock_guard<std::mutex> guard(controlsMutex);controls=std::move(c);
}
void Render(const Options& o,bool menu) {
    auto command=CopyControls();if(command.panic)return;
    bool enabled=command.esp;
    bool bones=command.bones;
    wantBones=enabled&&bones;distanceLimit=std::clamp(o.maxDistance,1,10000);
    Snapshot frame=CopySnapshot();
    bool fresh=frame.ready&&GetTickCount64()-frame.time<500;
    auto dl=ImGui::GetBackgroundDrawList();auto size=ImGui::GetIO().DisplaySize;
    auto screen=[&](Point p){return ImVec2(p.xy.x*size.x,p.xy.y*size.y);};
    int drawn=0;
    if(enabled&&fresh)for(const auto& p:frame.entities){
        if(p.distance>o.maxDistance)continue;
        auto tint=Tint(p.role,o);
        if(bones){
            static const int links[][2]={{0,7},{7,8},{8,9},{9,10},{8,11},{11,13},{13,15},{15,17},{8,12},{12,14},{14,16},{16,18},{0,1},{1,3},{3,5},{0,2},{2,4},{4,6}};
            for(auto& edge:links)if(p.bones[edge[0]].valid&&p.bones[edge[1]].valid){auto a=screen(p.bones[edge[0]]),b=screen(p.bones[edge[1]]);dl->AddLine(a,b,IM_COL32(0,0,0,220),float(o.thickness+2));dl->AddLine(a,b,tint,float(o.thickness));}
        }
        if(!p.boxValid)continue;
        float left=p.boxMin.x*size.x,right=p.boxMax.x*size.x;
        float top=p.boxMin.y*size.y,bottom=p.boxMax.y*size.y;
        float h=bottom-top,w=(right-left)*o.boxWidth*.01f,cx=(left+right)*.5f;
        if(h<2||h>size.y*8||cx+w/2<0||cx-w/2>size.x||bottom<0||top>size.y)continue;
        if(o.boxes){if(o.boxStyle==0)dl->AddRect({cx-w/2,top},{cx+w/2,bottom},IM_COL32(0,0,0,220),0,0,3);if(o.boxStyle==0)dl->AddRect({cx-w/2,top},{cx+w/2,bottom},tint);
        else{float length=std::min(w,h)*.25f;for(int x=0;x<2;++x)for(int y=0;y<2;++y){ImVec2 c{cx+(x?1:-1)*w/2,y?bottom:top};dl->AddLine(c,{c.x+(x?-length:length),c.y},tint);dl->AddLine(c,{c.x,c.y+(y?-length:length)},tint);}}}
        if(o.healthBar&&p.healthKnown){
            float fraction=std::clamp(p.hp/p.maxHp,0.f,1.f);ImVec2 a{o.healthSide?cx+w/2+3:cx-w/2-7,top},b{a.x+4,bottom};
            dl->AddRectFilled(a,b,IM_COL32(0,0,0,210));dl->AddRectFilled({a.x+1,b.y-(h-2)*fraction-1},{b.x-1,b.y-1},IM_COL32(int(255*(1-fraction)),int(230*fraction),75,255));
        }
        if(o.names&&(!o.hideDistantNames||p.distance<=o.nameDistance))Label(dl,PlayerLabelPosition(o.nameAnchor,p.name,cx-w/2,top,cx+w/2,bottom,float(o.textSize)),p.name,tint,float(o.textSize),o.labelBackground);
        std::string info=o.roles?PrettyRole(p.role):"";if(o.distance){if(!info.empty())info+="  ";info+=std::to_string(int(p.distance))+" m";}
        if(o.health&&p.healthKnown){if(!info.empty())info+="  ";info+=p.healthKnown?Number(p.hp)+"/"+Number(p.maxHp)+" HP":"HP --";}
        if(!info.empty()){auto at=PlayerLabelPosition(o.infoAnchor,info,cx-w/2,top,cx+w/2,bottom,float(o.textSize));if(o.names&&o.nameAnchor==o.infoAnchor)at.y+=(o.infoAnchor==0?-1:1)*(o.textSize+3);Label(dl,at,info,tint,float(o.textSize),o.labelBackground);}++drawn;
    }
    if(fresh){
        std::stable_sort(frame.markers.begin(),frame.markers.end(),[](const Marker& a,const Marker& b){return a.priority!=b.priority?a.priority>b.priority:a.distance<b.distance;});
        struct LabelRect{ImVec2 a,b;};std::vector<LabelRect> occupied;int shown=0;
        for(auto& marker:frame.markers){
            if(shown>=o.maxLabels)break;auto pos=screen(marker.point);
            const auto* image=marker.itemId>=0&&o.itemIcons?resources::ItemIcon(marker.itemId):nullptr;
            bool icon=image&&image->texture;
            auto label=marker.itemId<0||o.itemNames||!icon?marker.label:std::string{};
            if(marker.showDistance){if(!label.empty())label+="  ";label+=Number(marker.distance)+" m";}
            if(label.empty()&&!icon)continue;
            float fontSize=float(o.textSize);auto dimensions=ImGui::GetFont()->CalcTextSizeA(fontSize,10000,0,label.c_str());
            if(icon){dimensions.x=std::max(dimensions.x,float(o.itemIconSize*2));dimensions.y+=o.itemIconSize+4;}
            if(pos.x<0||pos.y<0||pos.x>size.x||pos.y>size.y)continue;
            LabelRect rect{};bool placed=false;
            for(int step=0;step<(o.declutter?4:1);++step){
                float y=pos.y-step*(dimensions.y+5);rect={{pos.x-dimensions.x/2-5,y-3},{pos.x+dimensions.x/2+5,y+dimensions.y+3}};
                if(rect.a.x<0||rect.b.x>size.x||rect.a.y<0||rect.b.y>size.y)continue;
                bool overlap=false;if(o.declutter)for(auto& r:occupied)if(rect.a.x<r.b.x&&rect.b.x>r.a.x&&rect.a.y<r.b.y&&rect.b.y>r.a.y){overlap=true;break;}
                if(!overlap){pos.y=y;placed=true;break;}
            }
            if(!placed)continue;occupied.push_back(rect);++shown;
            ImVec4 tint=ImGui::ColorConvertU32ToFloat4(marker.color);
            if(o.fadeLabels&&marker.limit>0)tint.w*=std::clamp((1.f-marker.distance/marker.limit)*2.f,.25f,1.f);
            if(marker.priority){dl->AddCircleFilled({rect.a.x+1,pos.y+fontSize/2},2.5f,IM_COL32(255,220,120,230));}
            auto color=ImGui::ColorConvertFloat4ToU32(tint);
            if(icon){
                if(o.labelBackground)dl->AddRectFilled(rect.a,rect.b,IM_COL32(5,9,15,int(175*tint.w)),3);
                float imageWidth=float(image->width),imageHeight=float(image->height);float fit=std::min(o.itemIconSize*2.f/imageWidth,float(o.itemIconSize)/imageHeight);
                ImVec2 a{pos.x-imageWidth*fit*.5f,pos.y},b{pos.x+imageWidth*fit*.5f,pos.y+imageHeight*fit};
                dl->AddImage((ImTextureID)(intptr_t)image->texture,a,b,{0,0},{1,1},IM_COL32(255,255,255,int(tint.w*255)));
                pos.y+=o.itemIconSize+4;
            }
            if(!label.empty())Label(dl,pos,label,color,fontSize,o.labelBackground&&!icon);
        }
        if(o.aim&&o.aimFovCircle){float fov=std::clamp(frame.cameraFov,10.f,150.f);float radius=tanf(std::clamp(o.aimFov,1,80)*.01745329252f)*size.y/(2*tanf(fov*.00872664626f));dl->AddCircle({size.x/2,size.y/2},radius,IM_COL32(79,125,255,170),96);}
        if(o.aimTargetLine&&frame.aimPoint.valid)dl->AddLine({size.x/2,size.y/2},screen(frame.aimPoint),IM_COL32(79,125,255,200));
    }
    demo_overlays::LiveFrame overlays;overlays.timers=RosterFresh(frame)?frame.timers:std::vector<std::string>{};overlays.config=gui::ActiveConfigName();overlays.waiting=!RosterFresh(frame);
    if(!overlays.waiting)for(auto& p:frame.roster){
        if(p.local)overlays.nickname=p.name;
        if(p.spectator&&p.watchingLocal)overlays.spectators.push_back({p.netId,p.name,p.watchingLocal?"YOU":p.watching});
    }
    auto mode=[](Bind bind){const char* modes[]={"[always]","[hold]","[toggled]","[inverse]"};return modes[std::clamp(bind.mode,0,3)];};
    overlays.hotkeys={{"ESP",mode(o.esp),enabled},{"Skeleton",mode(o.bones),enabled&&bones},{"Aim",mode(o.aimBind),command.aim},{"Freecam",mode(o.freecamBind),freecamCapturing.load()},{"Trigger",mode(o.triggerBind),command.trigger},{"Bunnyhop",mode(o.bhopBind),command.bhop}};
    demo_overlays::SetLiveFrame(std::move(overlays));
    unsigned mask=(o.watermark?1u:0)|(o.hotkeys?2u:0)|(o.spectators?4u:0)|(o.timers?8u:0);
    demo_overlays::Render(menu,mask&(gui::OverlayMask()|8u));
    auto flags=ImGuiWindowFlags_NoFocusOnAppearing|ImGuiWindowFlags_NoNav|(menu?0:ImGuiWindowFlags_NoInputs);


}

int TestBinds(std::ostream& log) {
 int failed=0;auto check=[&](bool ok,const char* name){log<<(ok?"PASS ":"FAIL ")<<name<<'\n';failed+=!ok;};
 auto event=[](bool down){ImGui::GetIO().AddKeyEvent(ImGuiKey_F9,down);runtime::RenderTestFrame();};
 BindState state;check(Active({0,0},state,false),"Always bind needs no key");
 check(!Active({0,1},state,false)&&!Active({0,2},state,false),"unassigned Hold and Toggle are inactive");
 event(true);check(Active({ImGuiKey_F9,1},state,false),"Hold activates on keydown");
 check(!Active({ImGuiKey_F9,1},state,true),"menu captures Hold input");
 check(!Active({ImGuiKey_F9,3},state,false),"inverse Hold disables on keydown");
 event(false);check(Active({ImGuiKey_F9,3},state,false),"inverse Hold activates on release");
 state={};check(!Active({ImGuiKey_F9,2},state,false),"Toggle starts inactive");
 event(true);check(Active({ImGuiKey_F9,2},state,false),"Toggle activates on fresh press");
 runtime::RenderTestFrame();check(Active({ImGuiKey_F9,2},state,false),"held key does not repeat Toggle");
 event(false);event(true);check(!Active({ImGuiKey_F9,2},state,false),"second press disables Toggle");
 event(false);event(true);check(!Active({ImGuiKey_F9,2},state,true),"menu input does not toggle ESP");
 event(false);return failed;
}
int TestSilentAim(std::ostream& log){
 int failures=0;auto check=[&](bool ok,const char* name){log<<(ok?"PASS ":"FAIL ")<<name<<'\n';failures+=!ok;};
 auto direction=[](SilentQuaternion q){return Vec3{2*(q.x*q.z+q.w*q.y),2*(q.y*q.z-q.w*q.x),1-2*(q.x*q.x+q.y*q.y)};};
 for(auto target:{Vec3{0,0,10},Vec3{10,0,0},Vec3{-10,3,-7},Vec3{0,10,0}}){SilentQuaternion q;bool valid=SilentRotation({0,0,0},target,q);auto actual=direction(q);auto expected=Scale(target,1/Distance({0,0,0},target));check(valid&&Distance(actual,expected)<.0001f,"pSilent quaternion points forward axis at selected target");}
 SilentQuaternion q;check(!SilentRotation({0,0,0},{0,0,0},q)&&!SilentRotation({NAN,0,0},{1,0,0},q),"pSilent rejects zero and non-finite directions");
 SilentSelection selection;selection.firearm=1;selection.target=2;selection.thread=7;selection.time=1000;
 check(SilentSelectionFresh(selection,1050,7)&&!SilentSelectionFresh(selection,1101,7)&&!SilentSelectionFresh(selection,999,7)&&!SilentSelectionFresh(selection,1050,8),"pSilent rejects stale targets and calls on another thread");
 SilentShotData shot;shot.ownerPosition={1,2,3,4,0};shot.timestamp=1234.5;SilentQuaternion desired;SilentRotation({0,0,0},{2,1,7},desired);
 auto barrier=api.writeBarrier;static void* written=nullptr;written=nullptr;api.writeBarrier=[](void*,void** field,void* value){*field=value;written=value;};
 auto target=reinterpret_cast<void*>(uintptr_t(0x1234567820ba6af8ULL));CommitSilentShot(shot,desired,{5,6,7,8,0},target);api.writeBarrier=barrier;
 check(shot.ownerPosition.x==1&&shot.ownerPosition.waypoint==4&&shot.timestamp==1234.5&&shot.hasTarget&&shot.target==target&&written==target&&shot.targetPosition.waypoint==8,"pSilent preserves owner position and timestamp while committing direction and target through GC barrier");
 return failures;
}
int TestUnityCapabilities(std::ostream& log){
    int failed=0;auto check=[&](bool ok,const char* name){log<<(ok?"PASS ":"FAIL ")<<name<<'\n';failed+=!ok;};
    auto oldNew=api.gcNew;auto oldTarget=api.gcTarget;auto oldFree=api.gcFree;
    static GcHandle released=0;released=0;
    api.gcNew=[](void*,bool)->GcHandle{return 0x1234567820ba6af8ULL;};
    api.gcTarget=[](GcHandle handle)->void*{return reinterpret_cast<void*>(handle);};
    api.gcFree=[](GcHandle handle){released=handle;};
    auto handle=api.gcNew(nullptr,false);auto target=reinterpret_cast<uintptr_t>(api.gcTarget(handle));api.gcFree(handle);
    check(handle==0x1234567820ba6af8ULL&&target==handle&&released==handle,"GC handle ABI preserves upper 32 bits through new, target and free");
    RootedObjects roots;roots.handles.push_back(handle);released=0;ReleaseRoots(roots);
    check(released==handle&&roots.handles.empty(),"scene cache releases full 64-bit GC handle");
    check(sizeof(FieldPatch{}.root)==8&&sizeof(LocalRendererState{}.root)==8&&sizeof(localModelRoot)==8,"patch and cosmetic owners store full GC handles");
    api.gcNew=oldNew;api.gcTarget=oldTarget;api.gcFree=oldFree;
    WorldBounds body{{0,1,0},{.4f,1,.3f}},head{{0,2,0},{.2f,.2f,.2f}};MergeBounds(body,head);
    check(ValidBounds(body)&&fabsf(body.center.y-body.extents.y)<.0001f&&fabsf(body.center.y+body.extents.y-2.2f)<.0001f,"merged body bounds keep real feet and top positions");
    check(!ValidBounds({{0,0,0},{0,1,1}}),"empty body bounds are rejected rather than drawing a floating box");
    ImVec2 low{},high{};Point top{{.5f,.2f},true},bottom{{.5f,.8f},true},center{{.5f,.5f},true},left{{.1f,.5f},true},right{{.9f,.5f},true};
    check(ScreenBodyBox(top,bottom,center,left,right,1920,1080,low,high)&&(high.x-low.x)*1920<=((high.y-low.y)*1080)*.801f,"oversized renderer-style widths cannot create square body boxes");
    center.xy.x=1.2f;check(!ScreenBodyBox(top,bottom,center,left,right,1920,1080,low,high),"offscreen body centre cannot create a giant edge box");
    center.xy.x=.5f;top.xy.y=-2;check(!ScreenBodyBox(top,bottom,center,left,right,1920,1080,low,high),"near-plane oversized height is rejected");
    Options toneOptions;toneOptions.chamsSaturation=0;auto gray=ChamsTone(toneOptions,0,0);
    check(fabsf(gray.x-gray.y)<.0001f&&fabsf(gray.y-gray.z)<.0001f,"chams saturation zero produces neutral gray");
    toneOptions.chamsOpacity=50;toneOptions.chamsStyle=3;auto glass=ChamsTone(toneOptions,0,0);
    check(fabsf(glass.w-.15f)<.0001f,"glass opacity combines material and user alpha");
    toneOptions.chamsRainbow=true;toneOptions.chamsSaturation=100;auto firstColor=ChamsTone(toneOptions,0,0),nextColor=ChamsTone(toneOptions,0,2);
    check(fabsf(firstColor.x-nextColor.x)+fabsf(firstColor.y-nextColor.y)+fabsf(firstColor.z-nextColor.z)>.1f,"rainbow changes material color over time");
    CameraFrameBase frameBase;frameBase.transform=0x1234567820ba6af8ULL;frameBase.localPosition={0,1.6f,0};frameBase.localAngles={0,45,0};
    Vec3 restoredPosition{1000,1000,1000},restoredAngles{};int releases=0;
    RestoreCameraBase(frameBase,[](GcHandle){return uintptr_t(1);},[&](uintptr_t,Vec3 p,Vec3 a){restoredPosition=p;restoredAngles=a;},[&](GcHandle){++releases;});
    check(frameBase.transform==0&&releases==1&&fabsf(restoredPosition.y-1.6f)<.0001f&&restoredPosition.x==0&&restoredAngles.y==45,"freecam exit restores saved local camera position and rotation");
    RestoreCameraBase(frameBase,[](GcHandle){return uintptr_t(1);},[&](uintptr_t,Vec3,Vec3){++releases;},[&](GcHandle){++releases;});
    check(releases==1,"camera restore is idempotent and releases handle exactly once");
    frameBase.transform=77;bool appliedToDestroyed=false;
    RestoreCameraBase(frameBase,[](GcHandle){return uintptr_t(0);},[&](uintptr_t,Vec3,Vec3){appliedToDestroyed=true;},[&](GcHandle){++releases;});
    check(!appliedToDestroyed&&frameBase.transform==0&&releases==2,"destroyed camera is not dereferenced during restore");
    Vec3 eye{0,1.6f,0},forward{0,0,1},cameraPosition=eye;
    for(int tick=0;tick<120;++tick){frameBase={GcHandle(1),eye,{0,0,0}};RestoreCameraBase(frameBase,[](GcHandle){return uintptr_t(1);},[&](uintptr_t,Vec3 p,Vec3){cameraPosition=p;},[](GcHandle){});cameraPosition=ThirdPersonTarget(cameraPosition,forward,2.5f,.15f);}
    check(fabsf(cameraPosition.z+2.5f)<.0001f&&fabsf(cameraPosition.y-1.75f)<.0001f,"third-person offset does not accumulate over 120 frames");
    check(LoadRobot()&&robotData.vertices==7214&&robotData.groups.size()==3&&robotData.clips.size()==3,"embedded CC0 robot geometry and animation data validate");
    check(!ScreenPoint({100,100,1},0,0).valid,"zero viewport rejects projection without division by zero");
    auto point=ScreenPoint({320,225,2},1280,900);check(point.valid&&fabsf(point.xy.x-.25f)<.0001f&&fabsf(point.xy.y-.75f)<.0001f,"world marker projection normalizes actual viewport dimensions");
    check(!ScreenPoint({100,100,-1},1280,900).valid,"markers behind camera rejected");
    check(!Project(nullptr,{0,0,0},1280,900).valid,"missing camera skips projection safely");
    const void** bindings[]={&cameraMain,&worldToScreen,&pixelWidth,&pixelHeight,&cameraTransform,&transformPosition,&boneTransform,&animatorAvatar,&avatarHuman};
    std::array<const void*,9> saved{};int token=0;
    for(int i=0;i<9;++i){saved[i]=*bindings[i];*bindings[i]=&token;}
    check(ProjectionReady()&&BonesReady(),"complete Unity bindings enable projection and skeleton separately");
    avatarHuman=nullptr;
    check(ProjectionReady()&&!BonesReady(),"missing Avatar method does not disable ESP projection");
    animatorAvatar=nullptr;boneTransform=nullptr;
    check(ProjectionReady(),"missing Animator methods do not disable ESP projection");
    cameraMain=nullptr;
    check(!ProjectionReady()&&std::string(ProjectionFailure()).find("Camera.get_main")!=std::string::npos,"missing camera method has a specific diagnostic");
    Snapshot roster;roster.rosterReady=true;roster.time=GetTickCount64();
    check(RosterFresh(roster),"player roster remains available without camera and skeleton bindings");
    for(int i=0;i<9;++i)*bindings[i]=saved[i];
    return failed;
}
int TestRoster(std::ostream& log) {
    int failed=0;auto check=[&](bool ok,const char* name){log<<(ok?"PASS ":"FAIL ")<<name<<'\n';failed+=!ok;};
    RosterPlayer local;local.name="local";local.role="ClassD";local.local=true;local.netId=1;
    RosterPlayer distant;distant.name="distant";distant.role="Scp079";distant.netId=2;distant.hasDistance=true;distant.distance=5000;
    RosterPlayer spectator;spectator.name="observer";spectator.role="Spectator";spectator.spectator=true;spectator.netId=3;spectator.targetId=1;
    RosterPlayer overwatch=spectator;overwatch.name="admin";overwatch.role="Overwatch";overwatch.overwatch=true;overwatch.netId=4;overwatch.targetId=2;
    RosterPlayer unknown=spectator;unknown.name="unknown";unknown.netId=5;unknown.targetId=0;
    RosterPlayer missing=spectator;missing.name="missing";missing.netId=6;missing.targetId=99;
    Snapshot test;test.roster={local,distant,spectator,overwatch,unknown,missing};test.rosterReady=true;test.time=GetTickCount64();
    ResolveWatching(test.roster);
    check(test.roster[2].watchingLocal&&test.roster[2].watching=="local","spectator target resolves to the local player");
    check(!test.roster[3].watchingLocal&&test.roster[3].watching=="distant","Overwatch target resolves without falsely flagging local player");
    check(!test.roster[4].watchingLocal&&test.roster[4].watching=="Unavailable","zero spectator target remains unavailable");
    check(!test.roster[5].watchingLocal&&test.roster[5].watching.find("99")!=std::string::npos,"unresolved target ID remains explicit");
    check(Matches(test.roster[1],0)&&Matches(test.roster[1],1),"distant and non-FPC roles remain in roster");
    check(Matches(test.roster[3],2)&&!Matches(test.roster[1],2),"spectator filter includes Overwatch and excludes active players");
    check(Matches(test.roster[2],3)&&!Matches(test.roster[3],3),"watching-you filter uses resolved target identity");
    check(RosterFresh(test)&&!test.ready,"player list is available without an ESP camera");
    auto saved=CopySnapshot();{std::lock_guard<std::mutex> guard(dataMutex);snapshot=test;}
    gui::SelectTab(3);runtime::RenderTestFrame();runtime::RenderTestFrame();
    test.time=GetTickCount64()-501;check(!RosterFresh(test),"stale player list is rejected");
    {std::lock_guard<std::mutex> guard(dataMutex);snapshot=std::move(saved);}
    return failed;
}
} // namespace scp
