void FinishChams(bool all);
void CaptureItemIcon(int id);
void ApplyChamsChildren(uintptr_t,int,const Options&);
// Included in GameOverlay.cpp's private namespace. Unity calls stay on LateUpdate.
void* CachedClass(const char* ns,const char* name){
    static std::map<std::string,void*> cache;
    std::string key=std::string(ns)+"/"+name;auto found=cache.find(key);
    if(found!=cache.end())return found->second;
    auto klass=Class(ns,name);if(klass)cache[key]=klass;return klass;
}
const void* Method(void* klass,const char* name,int count){
    if(!klass)return nullptr;
    static std::map<std::tuple<void*,std::string,int>,const void*> cache;
    auto key=std::make_tuple(klass,std::string(name),count);auto found=cache.find(key);
    if(found!=cache.end())return found->second;
    const void* result=nullptr;
    for(int depth=0;klass&&depth<32;++depth,klass=api.parent(klass)){
        result=api.method(klass,name,count);
        if(result&&Ptr(reinterpret_cast<uintptr_t>(result)))break;
        result=nullptr;
    }
    cache[key]=result;return result;
}
const void* ObjectMethod(uintptr_t object,const char* name,int count=0){return object&&Ptr(object)?Method(reinterpret_cast<void*>(Ptr(object)),name,count):nullptr;}
const void* StaticMethod(const char* ns,const char* type,const char* name,int count=0){return Method(CachedClass(ns,type),name,count);}
void* ObjectCall(uintptr_t object,const char* name,int count=0,void** args=nullptr){return Call(ObjectMethod(object,name,count),reinterpret_cast<void*>(object),args);}
template<class T> bool ObjectValue(uintptr_t object,const char* name,T& result,int count=0,void** args=nullptr){return Value(ObjectMethod(object,name,count),reinterpret_cast<void*>(object),result,args);}
bool Invoke(const void* method,uintptr_t object=0,void** args=nullptr){
    if(!method)return false;void* exception=nullptr;
    api.invoke(method,reinterpret_cast<void*>(object),args,&exception);return exception==nullptr;
}
template<class T> bool Set(uintptr_t object,const char* name,T value){void* args[]={&value};return Invoke(ObjectMethod(object,name,1),object,args);}
const void* Field(void* klass,const char* name){
    if(!api.field)return nullptr;
    static std::map<std::pair<void*,std::string>,const void*> cache;
    auto key=std::make_pair(klass,std::string(name));auto found=cache.find(key);if(found!=cache.end())return found->second;
    const void* field=nullptr;
    for(int depth=0;klass&&depth<32;++depth,klass=api.parent(klass))if((field=api.field(klass,name)))break;
    cache[key]=field;return field;
}
int Offset(uintptr_t object,const char* name){
    if(!object||!api.fieldOffset)return -1;auto field=Field(reinterpret_cast<void*>(Ptr(object)),name);
    return field?api.fieldOffset(field):-1;
}
template<class T> bool FieldValue(uintptr_t object,const char* name,T& result){int offset=Offset(object,name);if(offset<0)return false;result=Read<T>(object+offset);return true;}
template<class T> T GetField(uintptr_t object,const char* name){T value{};FieldValue(object,name,value);return value;}
template<class T> T StaticField(const char* ns,const char* type,const char* name){
    T result{};if(!api.staticGet)return result;auto f=Field(CachedClass(ns,type),name);if(f)api.staticGet(f,&result);return result;
}
template<class T> bool Write(uintptr_t address,const T& value){
    if(address<0x10000||address>0x7fffffffffffULL-sizeof(T))return false;
    __try {memcpy(reinterpret_cast<void*>(address),&value,sizeof(T));return true;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
std::vector<uintptr_t> Array(uintptr_t array,size_t limit=2048){
    std::vector<uintptr_t> result;if(!array)return result;auto count=Read<size_t>(array+0x18);if(count>limit)return result;
    result.reserve(count);for(size_t i=0;i<count;++i)if(auto p=Ptr(array+0x20+i*8))result.push_back(p);return result;
}
std::vector<uintptr_t> List(uintptr_t list,size_t limit=2048){
    std::vector<uintptr_t> result;if(!list)return result;int count=Read<int>(list+0x18);auto data=Ptr(list+0x10);
    if(count<0||static_cast<size_t>(count)>limit||!data||Read<size_t>(data+0x18)<static_cast<size_t>(count))return result;
    result.reserve(count);for(int i=0;i<count;++i)if(auto p=Ptr(data+0x20+i*8))result.push_back(p);return result;
}
bool GcAvailable(){return api.gcNew&&api.gcTarget&&api.gcFree;}
bool UnityAlive(uintptr_t object){return object&&Ptr(object+0x10)!=0;}
struct RootedObjects {std::vector<GcHandle> handles;ULONGLONG refreshed=0,lastUsed=0;};
std::map<std::string,RootedObjects> sceneObjects;
void ReleaseRoots(RootedObjects& objects){if(api.gcFree)for(auto h:objects.handles)api.gcFree(h);objects.handles.clear();}
std::vector<uintptr_t> FindScene(const char* ns,const char* name,ULONGLONG interval=750){
    std::vector<uintptr_t> objects;
    if(!GcAvailable()||!api.classType||!api.typeObject)return objects;
    auto& cache=sceneObjects[std::string(ns)+"/"+name];auto now=GetTickCount64();cache.lastUsed=now;
    if(!cache.refreshed||now-cache.refreshed>=interval){
        auto klass=CachedClass(ns,name);auto find=StaticMethod("UnityEngine","Object","FindObjectsByType",2);
        if(!klass||!find)return objects;
        auto type=api.typeObject(api.classType(klass));int sort=0;void* args[]={type,&sort};
        auto array=reinterpret_cast<uintptr_t>(Call(find,nullptr,args));
        // A temporary root keeps the result array alive while new handles allocate.
        GcHandle arrayRoot=array?api.gcNew(reinterpret_cast<void*>(array),false):0;
        std::vector<GcHandle> next;
        for(auto object:Array(array,8192))if(UnityAlive(object))if(auto root=api.gcNew(reinterpret_cast<void*>(object),false))next.push_back(root);
        if(arrayRoot)api.gcFree(arrayRoot);ReleaseRoots(cache);cache.handles=std::move(next);cache.refreshed=now;
    }
    for(auto h:cache.handles){auto p=reinterpret_cast<uintptr_t>(api.gcTarget(h));if(UnityAlive(p))objects.push_back(p);}
    return objects;
}
// Reversible primitive/value-type overrides. The latest externally changed value
// becomes the restoration baseline, instead of overwriting newer game state.
struct FieldPatch {GcHandle root=0;int offset=0;size_t size=0;std::array<unsigned char,32> original{},applied{};unsigned long long touched=0;};
std::map<std::pair<uintptr_t,int>,FieldPatch> patches;
unsigned long long patchFrame=0;
FieldPatch* CapturePatch(uintptr_t object,int offset,size_t size){
    if(!object||offset<0||size>32||!GcAvailable())return nullptr;
    auto key=std::make_pair(object,offset);auto found=patches.find(key);
    if(found==patches.end()){
        FieldPatch patch;patch.root=api.gcNew(reinterpret_cast<void*>(object),true);if(!patch.root)return nullptr;
        patch.offset=offset;patch.size=size;
        for(size_t i=0;i<size;++i)patch.original[i]=patch.applied[i]=Read<unsigned char>(object+offset+i);
        found=patches.emplace(key,patch).first;
    }
    auto& patch=found->second;if(patch.size!=size)return nullptr;
    bool changed=false;for(size_t i=0;i<size;++i)changed|=Read<unsigned char>(object+offset+i)!=patch.applied[i];
    if(changed)for(size_t i=0;i<size;++i)patch.original[i]=Read<unsigned char>(object+offset+i);
    patch.touched=patchFrame;return &patch;
}
template<class T> T PatchOriginal(uintptr_t object,const char* name){
    T value{};int offset=Offset(object,name);auto p=CapturePatch(object,offset,sizeof(T));
    if(p)memcpy(&value,p->original.data(),sizeof(T));else if(offset>=0)value=Read<T>(object+offset);return value;
}
template<class T> void Patch(uintptr_t object,const char* name,T value){
    int offset=Offset(object,name);auto p=CapturePatch(object,offset,sizeof(T));
    if(p&&Write(object+offset,value))memcpy(p->applied.data(),&value,sizeof(T));
}
void FinishPatches(bool all=false){
    FinishChams(all);
    auto now=GetTickCount64();
    for(auto it=sceneObjects.begin();it!=sceneObjects.end();)if(all||now-it->second.lastUsed>5000){ReleaseRoots(it->second);it=sceneObjects.erase(it);}else ++it;
    for(auto it=patches.begin();it!=patches.end();){auto& patch=it->second;
        if(!all&&patch.touched==patchFrame){++it;continue;}
        auto object=reinterpret_cast<uintptr_t>(api.gcTarget(patch.root));
        if(object){bool ours=true;for(size_t i=0;i<patch.size;++i)ours&=Read<unsigned char>(object+patch.offset+i)==patch.applied[i];
            if(ours)for(size_t i=0;i<patch.size;++i)Write(object+patch.offset+i,patch.original[i]);}
        api.gcFree(patch.root);it=patches.erase(it);
    }
}
std::string PrettyRole(const std::string& role){
    if(role=="ClassD")return "Class-D";if(role=="Scp0492")return "SCP-049-2";
    if(role.rfind("Scp",0)==0)return "SCP-"+role.substr(3);
    if(role.rfind("Ntf",0)==0)return "MTF "+role.substr(3);
    if(role.rfind("Chaos",0)==0)return "Chaos "+role.substr(5);
    return role;
}
bool Health(uintptr_t hub,uintptr_t local,float& value,float& maximum){
    auto stats=Ptr(hub+0x98);if(!stats)return false;
    bool permitted=hub==local;
    auto localRole=Ptr(Ptr(local+0x90)+0x90);
    if(localRole&&IsA(localRole,"SpectatorRole")){
        auto target=Read<unsigned>(localRole+0x90),netId=Read<unsigned>(Ptr(hub+0x80)+0x30);
        permitted|=target&&target==netId;
    }
    for(auto stat:Array(Ptr(stats+0x98),32))if(IsA(stat,"HealthStat")){
        int mode=-1;if(!ObjectValue(stat,"get_Mode",mode))return false;
        if(mode!=2&&!permitted)return false;
        if(!ObjectValue(stat,"get_CurValue",value)||!ObjectValue(stat,"get_MaxValue",maximum))return false;
        return std::isfinite(value)&&std::isfinite(maximum)&&maximum>0&&value>=0&&value<=maximum*1.1f;
    }
    return false;
}
float Distance(Vec3 a,Vec3 b){return sqrtf((a.x-b.x)*(a.x-b.x)+(a.y-b.y)*(a.y-b.y)+(a.z-b.z)*(a.z-b.z));}
Vec3 Add(Vec3 a,Vec3 b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
Vec3 Scale(Vec3 a,float t){return {a.x*t,a.y*t,a.z*t};}
bool Position(uintptr_t object,Vec3& position){
    auto transform=reinterpret_cast<uintptr_t>(ObjectCall(object,"get_transform"));
    return transform&&ObjectValue(transform,"get_position",position)&&Finite(position);
}
struct WorldBounds {Vec3 center,extents;};
bool ValidBounds(const WorldBounds& bounds){
    return Finite(bounds.center)&&Finite(bounds.extents)&&bounds.extents.x>0&&bounds.extents.y>0&&bounds.extents.z>0&&bounds.extents.x<5&&bounds.extents.y<5&&bounds.extents.z<5;
}
void MergeBounds(WorldBounds& target,const WorldBounds& next){
    auto a=Add(target.center,Scale(target.extents,-1)),b=Add(target.center,target.extents);
    auto c=Add(next.center,Scale(next.extents,-1)),d=Add(next.center,next.extents);
    Vec3 low{std::min(a.x,c.x),std::min(a.y,c.y),std::min(a.z,c.z)},high{std::max(b.x,d.x),std::max(b.y,d.y),std::max(b.z,d.z)};
    target.center=Scale(Add(low,high),.5f);target.extents=Scale(Add(high,Scale(low,-1)),.5f);
}
bool PlayerBounds(uintptr_t movement,Vec3 origin,WorldBounds& result){
    // Renderer AABBs include padded skinning bounds, weapons and effects. Use body physics only.
    auto controller=reinterpret_cast<uintptr_t>(ObjectCall(movement,"get_CharController"));
    if(controller){float height=0,radius=0;Vec3 center{},scale{1,1,1};
        auto transform=reinterpret_cast<uintptr_t>(ObjectCall(controller,"get_transform"));
        if(transform&&ObjectValue(controller,"get_height",height)&&ObjectValue(controller,"get_radius",radius)&&ObjectValue(controller,"get_center",center)){
            ObjectValue(transform,"get_lossyScale",scale);Vec3 world{};void* args[]={&center};
            if(ObjectValue(transform,"TransformPoint",world,1,args)){
                result={world,{radius*std::max(fabsf(scale.x),fabsf(scale.z)),height*fabsf(scale.y)*.5f,radius*std::max(fabsf(scale.x),fabsf(scale.z))}};
                if(ValidBounds(result)&&Distance(result.center,origin)<3)return true;
            }
        }
    }
    bool found=false;auto model=Ptr(movement+0xa0);
    for(auto hitbox:Array(reinterpret_cast<uintptr_t>(ObjectCall(model,"get_Hitboxes")),128)){
        for(auto collider:Array(GetField<uintptr_t>(hitbox,"<TargetColliders>k__BackingField"),32)){
            WorldBounds bounds{};
            if(!UnityAlive(collider)||!ObjectValue(collider,"get_bounds",bounds)||!ValidBounds(bounds)||Distance(bounds.center,origin)>3)continue;
            if(found)MergeBounds(result,bounds);else{result=bounds;found=true;}
        }
    }
    return found&&ValidBounds(result)&&result.extents.y>.1f;
}
bool ScreenBodyBox(Point top,Point bottom,Point center,Point left,Point right,int width,int height,ImVec2& low,ImVec2& high){
    if(width<=0||height<=0||!top.valid||!bottom.valid||!center.valid||!left.valid||!right.valid)return false;
    if(center.xy.x<0||center.xy.x>1||center.xy.y<0||center.xy.y>1)return false;
    float y0=std::min(top.xy.y,bottom.xy.y),y1=std::max(top.xy.y,bottom.xy.y);
    float h=(y1-y0)*height;if(!std::isfinite(h)||h<2||h>height*1.25f)return false;
    float w=fabsf(right.xy.x-left.xy.x)*width;if(!std::isfinite(w)||w<=0)return false;
    // Stable standing/crouched silhouette; never a projected 3D cube near the camera plane.
    w=std::clamp(w,h*.25f,h*.8f);float cx=(top.xy.x+bottom.xy.x)*.5f;
    low={cx-w*.5f/width,y0};high={cx+w*.5f/width,y1};
    return std::isfinite(low.x)&&std::isfinite(high.x);
}
bool ProjectBody(void* camera,Vec3 top,Vec3 bottom,float radius,Vec3 cameraRight,int width,int height,ImVec2& low,ImVec2& high){
    if(!Finite(top)||!Finite(bottom)||!std::isfinite(radius)||radius<=0)return false;
    Vec3 center=Scale(Add(top,bottom),.5f);cameraRight.y=0;
    float length=sqrtf(cameraRight.x*cameraRight.x+cameraRight.z*cameraRight.z);if(length<.1f)return false;
    Vec3 offset=Scale(cameraRight,radius/length);
    return ScreenBodyBox(Project(camera,top,width,height),Project(camera,bottom,width,height),Project(camera,center,width,height),Project(camera,Add(center,Scale(offset,-1)),width,height),Project(camera,Add(center,offset),width,height),width,height,low,high);
}
std::string Number(float number){char text[32]{};sprintf_s(text,"%.0f",number);return text;}
void MarkerAt(Snapshot& frame,void* camera,Vec3 origin,Vec3 position,std::string label,ImU32 color,int limit){
    if(!frame.ready||!Finite(position)||frame.markers.size()>=768)return;
    float distance=Distance(origin,position);if(!std::isfinite(distance)||distance>limit)return;
    auto point=Project(camera,position,frame.width,frame.height);if(point.valid)frame.markers.push_back({std::move(label),point,distance,color});
}
uintptr_t ItemTemplate(int id){
    auto dict=reinterpret_cast<uintptr_t>(Call(StaticMethod("InventorySystem","InventoryItemLoader","get_AvailableItems")));
    if(!dict)return 0;void* args[]={&id};return reinterpret_cast<uintptr_t>(ObjectCall(dict,"get_Item",1,args));
}
bool CardPermissions(uintptr_t pickup,int id,unsigned& permissions){
    permissions=0;auto serial=Read<unsigned short>(pickup+0x8c);
    auto custom=StaticField<uintptr_t>("InventorySystem.Items.Keycards","CustomPermsDetail","CustomPermissions");
    if(custom){unsigned short flags=0;bool found=false;void* args[]={&serial,&flags};
        if(ObjectValue(custom,"TryGetValue",found,2,args)&&found){permissions=flags;return true;}}
    auto item=ItemTemplate(id);if(!item)return false;bool known=false;
    for(auto detail:Array(Ptr(item+0xb0),32))if(IsA(detail,"PredefinedPermsDetail")){
        unsigned short flags=0;void* args[]={nullptr};
        if(ObjectValue(detail,"GetPermissions",flags,1,args)){permissions|=flags;known=true;}
    }
    return known;
}
std::string FriendlyItem(int id){
    std::string name=ItemLabel(id);
    if(name.rfind("Keycard",0)==0){name.erase(0,7);std::string pretty="Keycard: ";for(size_t i=0;i<name.size();++i){if(i&&name[i]>='A'&&name[i]<='Z'&&name[i-1]>='a'&&name[i-1]<='z')pretty+=' ';pretty+=name[i];}return pretty;}
    static const std::map<int,std::string> names={{13,"COM-15"},{19,"12 gauge"},{20,"E11-SR"},{21,"Crossvec"},{22,"5.56x45 mm"},{23,"FSP-9"},{24,"Logicer"},{25,"HE grenade"},{26,"Flash grenade"},{27,".44 magnum"},{28,"7.62x39 mm"},{29,"9x19 mm"},{30,"COM-18"},{39,"Revolver"},{40,"AK"},{41,"Shotgun"},{47,"Particle Disruptor"},{48,"COM-45"},{50,"Jailbird"},{52,"FR-MG-0"},{53,"A7"},{61,"Surface access pass"},{62,"SCP-127"},{16,"Micro HID"},{36,"Light armor"},{37,"Combat armor"},{38,"Heavy armor"}};
    auto found=names.find(id);if(found!=names.end())return found->second;
    if(name.rfind("SCP",0)==0)name.insert(3,"-");return name;
}
int ItemCategory(int id){
    std::string name=ItemLabel(id);
    if(name.rfind("Keycard",0)==0||id==61)return 0;
    if(name.rfind("Gun",0)==0||id==47||id==50)return 1;
    if(name.rfind("Ammo",0)==0)return 2;
    if(id==14||id==33||id==34)return 3;
    if(name.rfind("SCP",0)==0||name.rfind("Scp",0)==0||id==16||id==51)return 4;
    if(name.find("Grenade")!=std::string::npos)return 5;
    if(name.rfind("Armor",0)==0)return 6;
    return 7;
}
std::vector<int> EquippedAmmo(uintptr_t local){
    static uintptr_t previousLocal=0;static ULONGLONG refreshed=0;static std::vector<int> result;
    auto now=GetTickCount64();if(local==previousLocal&&now-refreshed<250)return result;
    previousLocal=local;refreshed=now;result.clear();if(!local)return result;
    auto inventory=GetField<uintptr_t>(local,"inventory");if(!inventory)return result;
    std::vector<uintptr_t> items;auto current=GetField<uintptr_t>(inventory,"_curInstance");if(current)items.push_back(current);
    auto info=GetField<uintptr_t>(inventory,"UserInventory"),dictionary=GetField<uintptr_t>(info,"Items");
    auto entries=Ptr(dictionary+0x18);int count=Read<int>(dictionary+0x20);
    if(entries&&count>=0&&count<=64&&Read<size_t>(entries+0x18)>=size_t(count))for(int i=0;i<count;++i){
        auto entry=entries+0x20+i*24;auto item=Ptr(entry+16);
        if(Read<int>(entry)>=0&&item&&std::find(items.begin(),items.end(),item)==items.end())items.push_back(item);
    }
    for(auto item:items)if(IsA(item,"Firearm"))for(auto module:Array(GetField<uintptr_t>(item,"_modules"),256)){
        int ammo=-1;if(ObjectValue(module,"get_AmmoType",ammo)&&ItemCategory(ammo)==2&&std::find(result.begin(),result.end(),ammo)==result.end())result.push_back(ammo);
    }
    return result;
}
void CollectWorld(Snapshot& frame,const Controls& c,void* camera,Vec3 origin,uintptr_t local){
    const auto& o=c.options;
    if((o.items||o.chamsLoot)&&frame.ready){
      const bool enabled[]={o.keycards,o.weapons,o.ammo,o.medical,o.scpItems,o.grenades,o.armor,o.otherItems};
      auto ammo=EquippedAmmo(local);
      for(auto pickup:FindScene("InventorySystem.Items.Pickups","ItemPickupBase")){
        int id=Read<int>(pickup+0x88),category=ItemCategory(id);if(!enabled[category])continue;
        if(o.items&&o.itemIcons)CaptureItemIcon(id);
        bool matching=category!=2||std::find(ammo.begin(),ammo.end(),id)!=ammo.end();
        if(category==2&&o.compatibleAmmo&&!matching)continue;
        if(category==0&&o.cardPermissions){unsigned flags=0;if(!CardPermissions(pickup,id,flags))continue;
            if(o.cardRequireAll?(flags&o.cardPermissions)!=o.cardPermissions:!(flags&o.cardPermissions))continue;}
        bool useful=(o.usefulCategories&(1u<<category))&&matching;
        if(o.lootMode==2&&!useful)continue;
        Vec3 pos{};if(!ObjectValue(pickup,"get_Position",pos)&&!Position(pickup,pos))continue;
        if(o.chamsLoot&&Distance(origin,pos)<=o.chamsDistance)ApplyChamsChildren(pickup,2,o);
        if(!o.items)continue;
        const ImU32 colors[]={IM_COL32(255,215,95,255),IM_COL32(120,180,255,255),IM_COL32(175,195,220,255),IM_COL32(105,235,150,255),IM_COL32(230,135,255,255),IM_COL32(255,155,100,255),IM_COL32(155,205,215,255),IM_COL32(210,215,225,255)};
        auto count=frame.markers.size();int limit=o.categoryDistances?o.itemRanges[category]:o.itemDistance;
        MarkerAt(frame,camera,origin,pos,FriendlyItem(id),colors[category],limit);
        if(frame.markers.size()>count){auto& marker=frame.markers.back();marker.priority=useful&&o.lootMode!=0;marker.limit=float(limit);marker.itemId=id;marker.showDistance=o.itemDistanceText;}
      }
    }
    if(o.navigation&&frame.ready){
        for(auto room:FindScene("MapGeneration","RoomIdentifier",1500)){
            int id=Read<int>(room+0x34);bool exit=id==27||id==28,checkpoint=id==3||id==4||id==13||id==14||id==15;
            if(exit?!o.navExits:id==10?!o.nav914:id==22?!o.navMicro:id==31?!o.navIntercom:checkpoint?!o.navCheckpoints:!o.navRooms)continue;
            std::string name=RoomLabel(id);if(id==0)continue;
            if(name.size()>3&&(name.rfind("Lcz",0)==0||name.rfind("Hcz",0)==0))name=name.substr(3);
            else if(name.rfind("Ez",0)==0)name=name.substr(2);
            std::string readable;for(size_t i=0;i<name.size();++i){if(i&&name[i]>='A'&&name[i]<='Z'&&name[i-1]>='a'&&name[i-1]<='z')readable+=' ';readable+=name[i];}name=readable;
            if(id==10)name="SCP-914";if(id==22)name="Micro HID room";if(id==27)name="Gate A";if(id==28)name="Gate B";if(id==31)name="Intercom room";
            Vec3 pos=Read<Vec3>(room+0x54);if(!Finite(pos)||(!pos.x&&!pos.y&&!pos.z))if(!Position(room,pos))continue;
            MarkerAt(frame,camera,origin,pos,name,exit?IM_COL32(100,255,190,255):IM_COL32(100,200,245,255),o.navDistance);
        }
        if(o.navLifts)for(auto lift:FindScene("Interactables.Interobjects","ElevatorChamber")){
            Vec3 pos{};if(Position(lift,pos))MarkerAt(frame,camera,origin,pos,std::string("Lift ")+ElevatorLabel(Read<int>(lift+0x78)),IM_COL32(100,220,220,255),o.navDistance);
        }
        if(o.navIntercom)for(auto intercom:FindScene("PlayerRoles.Voice","Intercom")){
            float time=0;ObjectValue(intercom,"get_RemainingTime",time);auto pos=Read<Vec3>(intercom+0x9c);
            MarkerAt(frame,camera,origin,pos,"Intercom "+Number(time)+"s",IM_COL32(150,205,255,255),o.navDistance);
        }
    }
    if((o.navigation&&o.navGenerators)||o.timers)for(auto generator:FindScene("MapGeneration.Distributors","Scp079Generator")){
        bool engaged=false,activating=false;float time=0;
        ObjectValue(generator,"get_Engaged",engaged);ObjectValue(generator,"get_Activating",activating);ObjectValue(generator,"get_TimeLeft",time);
        std::string text=engaged?"Generator: engaged":activating?"Generator: "+Number(time)+"s":"Generator: idle";
        if(o.timers)frame.timers.push_back(text);
        if(o.navigation&&o.navGenerators){Vec3 pos{};if(Position(generator,pos))MarkerAt(frame,camera,origin,pos,text,IM_COL32(255,200,90,255),o.navDistance);}
    }
    for(auto& marker:frame.markers)if(marker.limit==0){marker.limit=float(o.navDistance);marker.showDistance=o.navDistanceText;marker.priority=true;}
}
bool lightsOverridden=false;
void RoomLights(bool enabled){
    if(!enabled&&!lightsOverridden)return;
    for(auto controller:FindScene("","RoomLightController",2000)){
        bool blackout=!Read<bool>(controller+0x91);
        auto list=reinterpret_cast<uintptr_t>(ObjectCall(controller,"get_LightsInRoom"));
        for(auto light:List(list,512)){bool value=enabled?false:blackout;void* args[]={&value};Invoke(ObjectMethod(light,"SetBlackout",1),light,args);}
    }
    lightsOverridden=enabled;
}
void VisualFeatures(const Controls& c,uintptr_t local,uintptr_t role){
    const auto& o=c.options;
    RoomLights(o.fullbright&&!c.panic);
    if(c.panic)return;
    if(o.noFog){
        auto fog=reinterpret_cast<uintptr_t>(Call(StaticMethod("CustomRendering","FogController","get_Singleton")));
        auto effect=fog?reinterpret_cast<uintptr_t>(ObjectCall(fog,"get_FogEffect")):0;
        if(effect)Patch(effect,"enabled",false);
    }
    if(o.noFog||o.noPostFX||o.noFlash)for(auto volume:FindScene("UnityEngine.Rendering","Volume",2000)){
        auto profile=reinterpret_cast<uintptr_t>(ObjectCall(volume,"get_profile"));if(!profile)continue;
        for(auto component:List(Ptr(profile+0x18),128)){
            const char* name=api.name(reinterpret_cast<void*>(Ptr(component)));
            bool fog=!strcmp(name,"Fog");bool post=!strcmp(name,"MotionBlur")||!strcmp(name,"Bloom")||!strcmp(name,"DepthOfField")||!strcmp(name,"ChromaticAberration")||!strcmp(name,"FilmGrain")||!strcmp(name,"Vignette")||!strcmp(name,"LensDistortion");
            if((fog&&o.noFog)||(post&&o.noPostFX)||(o.noFlash&&!strcmp(name,"BlurEffect")))Patch(component,"active",false);
        }
    }
    if(o.noFlash&&local){
        auto effects=Ptr(local+0xd0);
        for(auto effect:Array(Ptr(effects+0x70),256)){
            const char* name=api.name(reinterpret_cast<void*>(Ptr(effect)));
            if(!strcmp(name,"Flashed")){
                auto volume=GetField<uintptr_t>(effect,"_processVolume");if(volume)Patch(volume,"weight",0.f);
                if(auto lighten=GetField<uintptr_t>(effect,"_lightenEffect"))Patch(lighten,"Opacity",0.f);
                if(auto darken=GetField<uintptr_t>(effect,"_darkenEffect"))Patch(darken,"Intensity",0.f);
            }
            if(!strcmp(name,"Blindness"))if(auto adjustment=GetField<uintptr_t>(effect,"_colorAdjustments"))Patch(adjustment,"active",false);
            if(!strcmp(name,"Concussed"))if(auto behavior=GetField<uintptr_t>(effect,"_postProcessBehavior"))if(auto volume=GetField<uintptr_t>(behavior,"_processVolume"))Patch(volume,"weight",0.f);
        }
        auto routines=reinterpret_cast<uintptr_t>(ObjectCall(role,"get_SubroutineModule"));
        for(auto routine:Array(routines?Ptr(routines+0x20):0,128))if(IsA(routine,"Scp173TeleportAbility"))if(auto volume=GetField<uintptr_t>(routine,"_blinkEffect"))Patch(volume,"weight",0.f);
    }
}
struct ShotHit {Vec3 point,normal;unsigned face;float distance;float u,v;int collider;};
struct AimCandidate {uintptr_t hub=0;Vec3 point{};unsigned netId=0;std::string name;};
std::map<int,uintptr_t> colliderOwners;
void RegisterHitboxes(uintptr_t model,uintptr_t hub){
    if(!model)return;
    auto hitboxes=reinterpret_cast<uintptr_t>(ObjectCall(model,"get_Hitboxes"));
    for(auto hitbox:Array(hitboxes,256))for(auto collider:Array(Ptr(hitbox+0x38),32)){
        int id=0;if(ObjectValue(collider,"GetInstanceID",id))colliderOwners[id]=hub;
    }
}
bool Enemy(uintptr_t local,uintptr_t target){
    if(!api.methods||!api.methodName||!api.paramCount||!api.param||!api.typeClass)return false;
    static const void* enemyMethod=nullptr;
    if(!enemyMethod){void* iterator=nullptr;auto klass=CachedClass("","HitboxIdentity");if(!klass)return false;
        while(auto method=api.methods(klass,&iterator)){
            if(strcmp(api.methodName(method),"IsEnemy")||api.paramCount(method)!=2)continue;
            auto first=api.typeClass(api.param(method,0)),second=api.typeClass(api.param(method,1));
            if(first&&second&&!strcmp(api.name(first),"ReferenceHub")&&!strcmp(api.name(second),"ReferenceHub")){enemyMethod=method;break;}
        }
    }
    if(!enemyMethod)return false;
    void* args[]={reinterpret_cast<void*>(local),reinterpret_cast<void*>(target)};bool result=false;
    return Value(enemyMethod,nullptr,result,args)&&result;
}
bool Ray(Vec3 from,Vec3 direction,float distance,ShotHit& hit,bool& collided){
    auto method=StaticMethod("UnityEngine","Physics","Raycast",6);int mask=-5,ignoreTriggers=1;
    void* args[]={&from,&direction,&hit,&distance,&mask,&ignoreTriggers};
    return method&&Value(method,nullptr,collided,args);
}
bool Visible(Vec3 from,const AimCandidate& target){
    float length=Distance(from,target.point);if(length<.1f)return true;
    Vec3 direction=Scale(Add(target.point,Scale(from,-1)),1.f/length);ShotHit hit{};bool collided=false;
    if(!Ray(from,direction,length+.05f,hit,collided))return false;
    if(!collided)return true;auto found=colliderOwners.find(hit.collider);
    return found!=colliderOwners.end()&&found->second==target.hub;
}
#include "SilentAim.inc"
std::atomic<uintptr_t> freeMotor{0};std::atomic<bool> freeLock{false};
using InputLockedFn=bool(__fastcall*)(void*,void*);InputLockedFn originalInputLocked=nullptr;void* inputLockedTarget=nullptr;
bool __fastcall HookInputLocked(void* self,void* method){return (freeLock&&reinterpret_cast<uintptr_t>(self)==freeMotor)?true:originalInputLocked(self,method);}
bool EnsureInputLock(uintptr_t motor){
    if(inputLockedTarget)return true;
    auto method=ObjectMethod(motor,"get_InputLocked");if(!method)return false;
    auto target=reinterpret_cast<void*>(Ptr(reinterpret_cast<uintptr_t>(method)));if(!target)return false;
    if(MH_CreateHook(target,reinterpret_cast<void*>(&HookInputLocked),reinterpret_cast<void**>(&originalInputLocked))!=MH_OK)return false;
    if(MH_EnableHook(target)!=MH_OK){MH_RemoveHook(target);return false;}inputLockedTarget=target;return true;
}
struct CameraFrameBase {GcHandle transform=0;Vec3 localPosition{},localAngles{};};
CameraFrameBase cameraFrameBase;
template<class Resolve,class Apply,class Release> void RestoreCameraBase(CameraFrameBase& state,Resolve resolve,Apply apply,Release release){
    if(!state.transform)return;
    auto object=resolve(state.transform);if(object)apply(object,state.localPosition,state.localAngles);
    release(state.transform);state={};
}
void RestoreFrameCamera(){
    RestoreCameraBase(cameraFrameBase,[](GcHandle root){auto object=reinterpret_cast<uintptr_t>(api.gcTarget(root));return UnityAlive(object)?object:uintptr_t(0);},
        [](uintptr_t object,Vec3 position,Vec3 angles){Set(object,"set_localPosition",position);Set(object,"set_localEulerAngles",angles);},
        [](GcHandle root){api.gcFree(root);});
}
Vec3 ThirdPersonTarget(Vec3 eye,Vec3 forward,float distance,float height){return Add(Add(eye,Scale(forward,-distance)),{0,height,0});}
bool CaptureFrameCamera(uintptr_t transform){
    if(!GcAvailable()||!UnityAlive(transform))return false;
    if(cameraFrameBase.transform)return true;
    CameraFrameBase saved;
    if(!ObjectValue(transform,"get_localPosition",saved.localPosition)||!ObjectValue(transform,"get_localEulerAngles",saved.localAngles)||!Finite(saved.localPosition)||!Finite(saved.localAngles))return false;
    saved.transform=api.gcNew(reinterpret_cast<void*>(transform),false);if(!saved.transform)return false;
    cameraFrameBase=saved;return true;
}
bool freeWasActive=false;Vec3 freePosition{},freeAngles{};unsigned long long freeSequence=0;
bool MoveFreecam(const Controls& c,uintptr_t movement,uintptr_t cameraTransformObject,float delta){
    auto motor=Ptr(movement+0x78);
    bool on=c.freecam&&!c.panic&&!c.menu&&c.foreground&&motor&&cameraTransformObject;
    if(on&&(!EnsureInputLock(motor)||!CaptureFrameCamera(cameraTransformObject)))on=false;
    if(!on){freeLock=false;freecamCapturing=false;freeWasActive=false;rawMouseX=rawMouseY=0;return false;}
    if(!freeWasActive){
        if(!ObjectValue(cameraTransformObject,"get_position",freePosition)||!ObjectValue(cameraTransformObject,"get_eulerAngles",freeAngles))return false;
        if(freeAngles.x>180)freeAngles.x-=360;freeSequence=c.sequence;
    }
    freeWasActive=true;freeMotor=motor;freeLock=true;freecamCapturing=true;
    float dx=float(rawMouseX.exchange(0)),dy=float(rawMouseY.exchange(0));
    freeSequence=c.sequence;dx=std::clamp(dx,-250.f,250.f);dy=std::clamp(dy,-250.f,250.f);
    freeAngles.y=remainderf(freeAngles.y+dx*.12f,360.f);freeAngles.x=std::clamp(freeAngles.x+dy*.12f,-89.f,89.f);
    const float rad=.01745329252f;float y=freeAngles.y*rad,p=freeAngles.x*rad;
    Vec3 forward{cosf(p)*sinf(y),-sinf(p),cosf(p)*cosf(y)},right{cosf(y),0,-sinf(y)};
    Vec3 move=Add(Scale(forward,float(c.forward)-float(c.back)),Scale(right,float(c.right)-float(c.left)));move.y+=float(c.up)-float(c.down);
    float norm=sqrtf(move.x*move.x+move.y*move.y+move.z*move.z);if(norm>1)move=Scale(move,1/norm);
    freePosition=Add(freePosition,Scale(move,std::clamp(delta,0.f,.1f)*c.options.freecamSpeed*(c.fast?3.f:1.f)));
    if(!Finite(freePosition)||!Finite(freeAngles)||!Set(cameraTransformObject,"set_position",freePosition)||!Set(cameraTransformObject,"set_eulerAngles",freeAngles)){
        RestoreFrameCamera();freeLock=false;freecamCapturing=false;freeWasActive=false;return false;
    }return true;
}
std::atomic<bool> clickHeld{false};std::atomic<ULONGLONG> releaseClick{0},triggerSince{0},lastTrigger{0};std::atomic<uintptr_t> triggerTarget{0};
void MouseButton(bool down){INPUT input{};input.type=INPUT_MOUSE;input.mi.dwFlags=down?MOUSEEVENTF_LEFTDOWN:MOUSEEVENTF_LEFTUP;SendInput(1,&input,sizeof(input));}
void ReleaseClick(){if(clickHeld.exchange(false)){MouseButton(false);}triggerTarget=0;triggerSince=0;}
void WeaponFeatures(const Controls& c,uintptr_t local,Snapshot& frame){
    if(c.panic||!local)return;auto item=Ptr(Ptr(local+0xa0)+0x98);
    if(!item||!IsA(item,"Firearm"))return;
    for(auto module:Array(Ptr(item+0x110),256)){
        if(c.options.recoil&&IsA(module,"RecoilPatternModule")){
            struct Recoil {float time,z,fov,up,side;};auto value=PatchOriginal<Recoil>(module,"<BaseRecoil>k__BackingField");
            float scale=std::clamp(c.options.recoilScale,0,100)/100.f;value.z*=scale;value.fov*=scale;value.up*=scale;value.side*=scale;
            Patch(module,"<BaseRecoil>k__BackingField",value);
        }

    }
}
void AimAndMovement(const Controls& c,uintptr_t local,uintptr_t movement,uintptr_t transform,void* camera,Vec3 origin,std::vector<AimCandidate>& candidates,Snapshot& frame,float delta){
    const auto& o=c.options;auto now=GetTickCount64();
    if(clickHeld&&(now>=releaseClick||c.panic||!c.foreground||c.menu))ReleaseClick();
    if(c.panic||c.menu||!c.foreground||freecamCapturing.load()||!movement){triggerTarget=0;triggerSince=0;return;}
    if(c.bhop){
        auto motor=reinterpret_cast<uintptr_t>(ObjectCall(movement,"get_Motor"));
        auto jump=GetField<uintptr_t>(motor,"JumpController");bool grounded=false,jumping=false;
        if(jump&&ObjectValue(movement,"get_IsGrounded",grounded)&&grounded&&ObjectValue(jump,"get_IsJumping",jumping)&&!jumping)
            Set(jump,"set_WantsToJump",true);
    }
    Vec3 forward{};if(!ObjectValue(transform,"get_forward",forward)||!Finite(forward))return;
    float bestAngle=float(o.aimFov);const AimCandidate* best=nullptr;
    if(c.aim)for(auto& candidate:candidates){
        float distance=Distance(origin,candidate.point);if(distance<1||distance>o.aimDistance)continue;
        if(o.aimEnemies&&!Enemy(local,candidate.hub))continue;
        auto dir=Scale(Add(candidate.point,Scale(origin,-1)),1/distance);
        float dot=std::clamp(dir.x*forward.x+dir.y*forward.y+dir.z*forward.z,-1.f,1.f);float angle=acosf(dot)*57.2957795f;
        if(angle>=bestAngle||(o.aimVisibility&&!Visible(origin,candidate)))continue;
        best=&candidate;bestAngle=angle;
    }
    if(best&&SelectSilentTarget(local,*best,origin)){
        frame.aimTarget=best->name;frame.aimPoint=Project(camera,best->point,frame.width,frame.height);
    }
    auto item=Ptr(Ptr(local+0xa0)+0x98);bool blocked=true;
    bool gun=item&&IsA(item,"Firearm")&&ObjectValue(item,"get_PrimaryActionBlocked",blocked)&&!blocked;
    if(!c.trigger||!gun){triggerTarget=0;triggerSince=0;return;}
    ShotHit hit{};bool collided=false;uintptr_t target=0;
    if(Ray(origin,forward,float(o.aimDistance),hit,collided)&&collided){auto owner=colliderOwners.find(hit.collider);if(owner!=colliderOwners.end())target=owner->second;}
    if(!target||target==local||(o.aimEnemies&&!Enemy(local,target))){triggerTarget=0;triggerSince=0;return;}
    if(triggerTarget!=target){triggerTarget=target;triggerSince=now;}
    if(!clickHeld&&now-triggerSince>=static_cast<ULONGLONG>(o.triggerDelay)&&now-lastTrigger>=100&&!(GetAsyncKeyState(VK_LBUTTON)&0x8000)){
        MouseButton(true);clickHeld=true;releaseClick=now+25;lastTrigger=now;
    }
}
#include "CameraModel.inc"
#include "Chams.inc"
#include "GamePreview.inc"
#include "LiveItemIcons.inc"
#include "NativeNoclip.inc"
void RestoreFeatures(){
    ClearSilentSelection();
    RestoreNativeNoclip();
    RestoreFrameCamera();
    RestoreCameraModel();
    freeLock=false;freecamCapturing=false;freeWasActive=false;ReleaseClick();RoomLights(false);
    FinishPatches(true);for(auto& pair:sceneObjects)ReleaseRoots(pair.second);sceneObjects.clear();
}
