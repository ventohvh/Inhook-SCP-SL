#define IMGUI_DEFINE_MATH_OPERATORS
#include "gui.h"
#include "DemoOverlays.h"
#include "RecoveredWidgets.h"
#include "RecoveredLayout.h"
#include "RecoveredAnimation.h"
#include "UiTransform.h"
#include <filesystem>
#include "OriginalMetrics.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "../src/Resources.h"
#include "../src/LootIcons.h"
#include "../src/UiTrace.h"
#include <windows.h>
#include <map>
#include <string>
#include <vector>
#include <algorithm>
#include <sstream>
#include <fstream>
#include <iomanip>
#include <cmath>
#include <functional>
#include <set>
#include <chrono>
#include <ctime>
namespace {
const std::map<std::string,std::string> strings={
#include "Strings.inc"
};
const char* L(const char* key) { auto i=strings.find(key); return i==strings.end()?key:i->second.c_str(); }
ImU32 C(int r,int g,int b,int a=255) { return IM_COL32(r,g,b,a); }
const ImU32 palettes[3][45]={
#include "RecoveredPalettes.inc"
};
int themeIndex=1;
ImU32 P(int index){return palettes[themeIndex][index];}
ImU32 text=P(0),white=P(2),muted=P(3),line=P(35),accent=P(19);
void ApplyPalette(int index){
    themeIndex=ImClamp(index,0,2);text=P(0);white=P(2);muted=P(3);line=P(35);accent=P(19);
    auto& c=ImGui::GetStyle().Colors;
    c[ImGuiCol_Text]=ImGui::ColorConvertU32ToFloat4(text);
    c[ImGuiCol_PopupBg]=ImGui::ColorConvertU32ToFloat4(P(16));
    c[ImGuiCol_Border]=ImGui::ColorConvertU32ToFloat4(P(35));
    c[ImGuiCol_FrameBg]=ImGui::ColorConvertU32ToFloat4(P(13));
    c[ImGuiCol_Header]=ImGui::ColorConvertU32ToFloat4(P(36));
    c[ImGuiCol_HeaderHovered]=ImGui::ColorConvertU32ToFloat4(P(42));
    c[ImGuiCol_CheckMark]=ImGui::ColorConvertU32ToFloat4(P(19));
}
ImVec2 base;
ui_transform::Space space{1,1,&base};
std::map<ImDrawList*,ui_transform::DrawList> drawLists;
ui_transform::DrawList* UiDraw(ImDrawList* raw){auto& d=drawLists[raw];d.raw=raw;d.space=&space;return &d;}
ui_transform::DrawList* draw;
namespace scaled {
void SetCursorScreenPos(ImVec2 p){ImGui::SetCursorScreenPos(space.Map(p));}
void SetNextWindowPos(ImVec2 p,ImGuiCond c=0){ImGui::SetNextWindowPos(space.Map(p),c);}
void SetNextWindowSize(ImVec2 p,ImGuiCond c=0){ImGui::SetNextWindowSize(space.Size(p),c);}
void SetNextWindowSizeConstraints(ImVec2 a,ImVec2 b){ImGui::SetNextWindowSizeConstraints(space.Size(a),space.Size(b));}
void SetNextItemWidth(float n){ImGui::SetNextItemWidth(n*space.scale);}
void Dummy(ImVec2 p){ImGui::Dummy(space.Size(p));}
bool BeginChild(const char* id,ImVec2 p,ImGuiChildFlags c=0,ImGuiWindowFlags w=0){return ImGui::BeginChild(id,space.Size(p),c,w);}
void PushStyleVar(ImGuiStyleVar v,ImVec2 p){ImGui::PushStyleVar(v,space.Size(p));}
void PushTextWrapPos(float n){ImGui::PushTextWrapPos(n*space.scale);}
void SetCursorPosY(float n){ImGui::SetCursorPosY(n*space.scale);}
}
float menuAlpha=1;
float ResolveScale(int choice){
 static const float choices[]={1,.75f,1,1.25f,1.5f,1.75f,2};
 if(choice)return choices[ImClamp(choice,1,6)];
 using DpiFn=UINT(WINAPI*)(HWND);static auto dpi=reinterpret_cast<DpiFn>(GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetDpiForWindow"));
 auto hwnd=static_cast<HWND>(ImGui::GetMainViewport()->PlatformHandleRaw);
 return dpi&&hwnd?ImClamp(dpi(hwnd)/96.f,.75f,2.f):1.f;
}
int tab=3,playerPage=0,weapon=0,inventorySelection=0;
int weaponByPage[2]{};
bool showSettings=false;
unsigned searchTarget=0,pendingPopup=0;
int requestedPanel=-1,wantedSettingsPage=-1;
std::map<std::string,float> animations;
char search[128]{},configName[64]="Global",scriptName[64]="New script";
std::string status;
struct Value { bool on=false; int number=0,choice=0; unsigned mask=0; float color[4]={0,.68f,.91f,1}; };
std::map<std::string,Value> values;
std::vector<std::string> configs={"Global"},scripts;
std::vector<std::string> inventoryItems;
std::map<std::string,std::map<std::string,Value>> snapshots;
enum Kind { Toggle,Slider,Combo,Multi,Color,Keybind,Special };
struct Row {
    Kind type; const char* key; const char* options=""; int lo=0,hi=100,initial=0; bool enabled=false,gear=false; const char* suffix="";
    unsigned originalId=0;const char* format="";const char* tooltip="";ImU32 initialColor=IM_COL32(0,174,232,255);int divisor=1;
};
struct OriginalNode {const char* key;const char* label;int column;unsigned icon;Row row;std::vector<unsigned> children,profiles;unsigned popup;};
const std::map<unsigned,OriginalNode> originalNodes={
#include "RecoveredUi.inc"
};
const unsigned pageIds[]={0x190,0x15F18,0x17D70,0x26B20,0x26BF0,0x28650,0x28890,0x2A200,0x2A2C8};
const char* weaponGroups="Global|Pistols|AutoSnipers|Snipers|Rifles|SMGs|Shotguns|Machineguns|AWP|SSG-08|AK-47|M4A1/M4A4|Deagle|R8 Revolver|AUG/SG553|Taser";

Row T(const char* k,bool on=false,bool gear=false) { return {Toggle,k,"",0,100,0,on,gear}; }
Row S(const char* k,int lo,int hi,int value,const char* suffix="",bool gear=false) { return {Slider,k,"",lo,hi,value,false,gear,suffix}; }
Row D(const char* k,const char* options,bool gear=false) { return {Combo,k,options,0,100,0,false,gear}; }
Row M(const char* k,const char* options,int mask=0,bool gear=false) { return {Multi,k,options,0,100,mask,false,gear}; }
std::vector<std::string> Split(const char* str) { std::vector<std::string> v; std::stringstream s(str); std::string p; while(std::getline(s,p,'|')) v.push_back(p); return v; }
std::string Lower(std::string s) { for(char& c:s) if(c>='A'&&c<='Z')c+=32; return s; }
void Text(ImVec2 p,const char* s,ImU32 color=text,float size=original_metrics::BodyFont,ImFont* f=nullptr) { draw->AddText(f?f:resources::body,size,base+p,color,s); }
void Icon(ImVec2 p,unsigned code,ImU32 color=accent,float size=14) { char utf[5]{}; ImTextCharToUtf8(utf,code); Text(p,utf,color,size,resources::icons); }
bool Hit(const char* id,ImVec2 p,ImVec2 size,const char* type="button",const char* label=nullptr,bool* b=nullptr,int* n=nullptr) {
    scaled::SetCursorScreenPos(base+p);
    bool pressed=ImGui::InvisibleButton(id,space.Size(size));
    if(ImGui::IsItemVisible())ui_trace::Add(label?label:id,type,space.Map(base+p),space.Map(base+p+size),b,n);
    if(ImGui::IsItemHovered())ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    return pressed;
}
float pageReveal=1,sidebarY=90,previewYaw=25,previewTarget=25,previewVelocity=0;
int animationPage=-1,previewSetting=25;
std::map<ImGuiID,float> hoverAnimations;
bool Button(const char* id,const char* label,ImVec2 p,ImVec2 size) {
    bool clicked=Hit(id,p,size,"button",label);
    float& hover=hoverAnimations[ImGui::GetItemID()];
    hover=recovered_animation::Approach(hover,ImGui::IsItemHovered(),18,ImGui::GetIO().DeltaTime,gui::AnimationSpeed());
    auto normal=ImGui::ColorConvertU32ToFloat4(P(13)),over=ImGui::ColorConvertU32ToFloat4(P(11));
    draw->AddRectFilled(base+p,base+p+size,ImGui::ColorConvertFloat4ToU32(ImVec4(normal.x+(over.x-normal.x)*hover,normal.y+(over.y-normal.y)*hover,normal.z+(over.z-normal.z)*hover,normal.w)),5);
    draw->AddRect(base+p,base+p+size,P(35),5);
    ImVec2 ts=resources::body->CalcTextSizeA(original_metrics::BodyFont,1000,0,label);
    Text(p+(size-ts)*.5f,label);
    return clicked;
}
void Hint(const char* key) {
    std::string k=std::string(key)+"_tooltip"; auto i=strings.find(k);
    if(i!=strings.end() && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) {
        scaled::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(10,10));
        ImGui::BeginTooltip(); scaled::PushTextWrapPos(350);ImGui::TextUnformatted(i->second.c_str());ImGui::PopTextWrapPos();ImGui::EndTooltip();ImGui::PopStyleVar();
    }
}
Value& State(const Row& r) {
    std::string key=r.originalId?"original/"+std::to_string(r.originalId):std::string(r.key).find("settings_")==0?std::string("settings/")+r.key:std::to_string(tab)+"/"+r.key;
    auto [it,added]=values.try_emplace(key);
    if(added) {
        it->second.on=r.enabled;it->second.number=r.initial;it->second.mask=r.initial;it->second.choice=r.initial;
        auto color=ImGui::ColorConvertU32ToFloat4(r.initialColor);it->second.color[0]=color.x;it->second.color[1]=color.y;it->second.color[2]=color.z;it->second.color[3]=color.w;
        if(std::string(r.key)=="main_other_windows")it->second.mask=(it->second.mask&~7u)|7u;
    }
    return it->second;
}
int ReadRecoveredChoice(unsigned id,void*){auto it=originalNodes.find(id);return it==originalNodes.end()?0:State(it->second.row).choice;}
bool IsRecoveredVisible(const Row& row){return recovered_widgets::IsVisible(row.originalId,ReadRecoveredChoice);}
void RenderRow(const Row& r,float x,float y,float w);
void PopupDetails(const Row& r) {
    if(!ImGui::BeginPopup("details"))return;
    auto found=originalNodes.find(r.originalId);
    if(found!=originalNodes.end() && found->second.popup) {
        auto& popup=originalNodes.at(found->second.popup);
        ImVec2 previous=base;auto* old=draw;base=ImGui::GetWindowPos();draw=UiDraw(ImGui::GetWindowDrawList());
        Text(ImVec2(15,10),L(r.key),white);
        float y=35;
        for(auto id:popup.children){auto& child=originalNodes.at(id);if(child.row.type==Special||!IsRecoveredVisible(child.row))continue;RenderRow(child.row,0,y,350);y+=37;}
        scaled::SetCursorScreenPos(base+ImVec2(350,y+6));scaled::Dummy(ImVec2(1,1));
        base=previous;draw=old;
    }
    ImGui::EndPopup();
}
void RenderRow(const Row& r,float x,float y,float w) {
    auto& v=State(r); ImGui::PushID(r.originalId?r.originalId:ImGui::GetID(r.key));
    if(pendingPopup&&pendingPopup==r.originalId){ImGui::OpenPopup("details");pendingPopup=0;}
    ImVec2 p(x,y);
    Text(p+ImVec2(15,11),L(r.key));
    if(searchTarget&&r.originalId==searchTarget)draw->AddRect(base+p,base+p+ImVec2(w,37),accent,5);
    if(r.gear) {
        float gx=x+w-(r.type==Slider||r.type==Combo||r.type==Multi?168.f:72.f);
        if(Hit("gear",ImVec2(gx,y+8),ImVec2(20,22),"gear",L(r.key))) ImGui::OpenPopup("details");
        Icon(ImVec2(gx+3,y+12),0xf013,text,14);
    }
    if(r.type==Toggle) {
        ImVec2 q(x+w-43,y+11);
        bool clicked=Hit("toggle",ImVec2(x,y),ImVec2(w-76,37),"toggle",L(r.key),&v.on);
        if(r.tooltip[0]&&ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)){scaled::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(10,10));ImGui::BeginTooltip();scaled::PushTextWrapPos(350);ImGui::TextUnformatted(r.tooltip);ImGui::PopTextWrapPos();ImGui::EndTooltip();ImGui::PopStyleVar();}else Hint(r.key);
        if(Hit("toggle-knob",q-ImVec2(2,3),ImVec2(32,22),"switch",L(r.key),&v.on))clicked=true;
        if(clicked)v.on=!v.on;
        draw->AddRectFilled(base+q,base+q+ImVec2(28,16),P(22),9);
        draw->AddRect(base+q,base+q+ImVec2(28,16),P(11),9);
        auto [animIt,fresh]=animations.try_emplace(std::to_string(r.originalId)+r.key,v.on?1.f:0.f);
        float& amount=animIt->second;amount=recovered_animation::Approach(amount,v.on,10.f,ImGui::GetIO().DeltaTime,gui::AnimationSpeed());
        ImVec4 a=ImGui::ColorConvertU32ToFloat4(P(20)),b=ImGui::ColorConvertU32ToFloat4(P(21));
        ImVec4 knob(a.x+(b.x-a.x)*amount,a.y+(b.y-a.y)*amount,a.z+(b.z-a.z)*amount,1);
        draw->AddCircleFilled(base+q+ImVec2(8.f+12.f*amount,8),7,ImGui::ColorConvertFloat4ToU32(knob),20);
    } else if(r.type==Slider) {
        const ImVec2 q(x+w-145,y+11);
        Hit("slider",q-ImVec2(0,4),ImVec2(85,20),"slider",L(r.key),nullptr,&v.number);
        if(ImGui::IsItemActive()) { float t=ImClamp(((ImGui::GetIO().MousePos.x-base.x)/space.scale-q.x)/83.f,0.f,1.f);v.number=r.lo+int(std::round(t*(r.hi-r.lo))); }
        v.number=ImClamp(v.number,r.lo,r.hi);
        float t=float(v.number-r.lo)/float(r.hi-r.lo);
        draw->AddRectFilled(base+q+ImVec2(0,5),base+q+ImVec2(83,9),P(23),3);
        draw->AddRectFilled(base+q+ImVec2(0,5),base+q+ImVec2(83*t,9),P(25),3);
        draw->AddCircleFilled(base+q+ImVec2(83*t,7),6,P(26),20);
        char buf[64];std::string fmt=r.format;
        if((v.number==0&&(fmt=="auto"||fmt=="damage"))||(v.number==-1&&fmt=="auto-minus-one"))strcpy_s(buf,"Auto");
        else if(fmt=="damage"&&v.number>100)sprintf_s(buf,"+%d",v.number-100);
        else if(r.divisor==10)sprintf_s(buf,fmt=="%.1f"?"%.1f":"%.1f°",v.number/10.);
        else if(fmt=="%d%%")sprintf_s(buf,"%d%%",v.number);
        else if(fmt.find("%d")!=std::string::npos && fmt.find('%',fmt.find('%')+1)==std::string::npos)sprintf_s(buf,fmt.c_str(),v.number);
        else sprintf_s(buf,"%d%s",v.number,r.suffix);
        draw->AddRectFilled(base+ImVec2(x+w-50,y+10),base+ImVec2(x+w-14,y+26),P(13),4);
        Text(ImVec2(x+w-46,y+12),buf,text,13,resources::OriginalFont(12));
    } else if(r.type==Combo||r.type==Multi) {
        auto options=Split(r.options); if(options.empty())options.emplace_back("Default");
        v.choice=ImClamp(v.choice,0,int(options.size())-1);
        std::string label=options[v.choice];
        if(r.type==Multi) { label.clear();for(unsigned i=0;i<options.size();++i)if(v.mask&(1u<<i)) {if(!label.empty())label+=", ";label+=options[i];} if(label.empty())label="Select"; }
        ImVec2 q(x+w-141,y+8),sz(126,21);
        if(Hit("combo",q,sz,"combo",L(r.key),nullptr,&v.choice))ImGui::OpenPopup("choices");
        if(r.type==Multi&&!ui_trace::items.empty()&&ui_trace::items.back().integer==&v.choice)ui_trace::items.back().mask=&v.mask;
        draw->AddRectFilled(base+q,base+q+sz,P(13),4);draw->AddRect(base+q,base+q+sz,P(11),4);
        draw->PushClipRect(base+q,base+q+ImVec2(111,21),true);Text(q+ImVec2(4,3),label.c_str());draw->PopClipRect();
        draw->AddLine(base+q+ImVec2(112,9),base+q+ImVec2(116,13),text);draw->AddLine(base+q+ImVec2(116,13),base+q+ImVec2(120,9),text);
        scaled::SetNextWindowSizeConstraints(ImVec2(126,0),ImVec2(300,300));
        scaled::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(8,6));
        if(ImGui::BeginPopup("choices")) {
            for(int i=0;i<int(options.size());++i) {
                bool selected=r.type==Multi?(v.mask&(1u<<i))!=0:v.choice==i;
                ImVec2 a=ImGui::GetCursorScreenPos();
                if(ImGui::Selectable(options[i].c_str(),selected,r.type==Multi?ImGuiSelectableFlags_DontClosePopups:0)) {if(r.type==Multi)v.mask^=1u<<i;else v.choice=i;}
                ui_trace::Add(options[i].c_str(),"choice",a,ImGui::GetItemRectMax(),nullptr,&v.choice);
            }
            ImGui::EndPopup();
        }
        ImGui::PopStyleVar();
    } else if(r.type==Color) {
        scaled::SetCursorScreenPos(base+ImVec2(x+w-62,y+8));
        ImGui::ColorEdit4("##color",v.color,ImGuiColorEditFlags_NoInputs|ImGuiColorEditFlags_AlphaPreviewHalf);
    } else if(r.type==Keybind) {
        static unsigned listening=0;
        char label[64];const char* keyName=v.number>=ImGuiKey_NamedKey_BEGIN&&v.number<ImGuiKey_NamedKey_END?ImGui::GetKeyName(static_cast<ImGuiKey>(v.number)):"-";sprintf_s(label,"[ %s ]",keyName);
        if(Button("bind",listening==r.originalId?"...":label,ImVec2(x+w-70,y+7),ImVec2(55,24)))listening=r.originalId;
        if(listening==r.originalId)for(int k=ImGuiKey_NamedKey_BEGIN;k<ImGuiKey_NamedKey_END;++k)if(ImGui::IsKeyPressed((ImGuiKey)k,false)&&k!=ImGuiKey_Insert&&k!=ImGuiKey_Delete&&k!=ImGuiKey_End){v.number=k==ImGuiKey_Escape?0:k;listening=0;break;}
    }
    if(r.gear)scaled::SetNextWindowSizeConstraints(ImVec2(350,40),ImVec2(350,500));
    scaled::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(12,10)); PopupDetails(r);ImGui::PopStyleVar();
    ImGui::PopID();
}
float Card(float x,float y,float w,const char* title,const std::vector<Row>& rows) {
    std::string caption=title;for(char& c:caption)if(c>='a'&&c<='z')c-=32;
    Text(ImVec2(x+15,y-19),caption.c_str(),muted,original_metrics::CardHeadingFont,resources::OriginalFont(4));
    float h=float(rows.size())*37.f;
    draw->AddRectFilled(base+ImVec2(x,y),base+ImVec2(x+w,y+h),P(12),recovered_layout::CardRounding);
    draw->AddRect(base+ImVec2(x,y),base+ImVec2(x+w,y+h),P(11),recovered_layout::CardRounding);
    ui_trace::group=title;
    int i=0;for(const auto& r:rows) { if(i)draw->AddLine(base+ImVec2(x+15,y+37.f*i),base+ImVec2(x+w-15,y+37.f*i),line);RenderRow(r,x,y+37.f*i++,w); }
    return y+h+37;
}
void Save();
void Load();
void DeleteConfig();
std::filesystem::path ConfigPath(const std::string& name);
bool AtomicWrite(const std::filesystem::path&,const std::string&);
int configSort=0,settingsPage=0;
char pageFilter[128]{};
std::string ConfigDate(const std::string& name){
    std::error_code error;auto stamp=std::filesystem::last_write_time(ConfigPath(name),error);if(error)return "Not saved";
    auto converted=std::chrono::time_point_cast<std::chrono::system_clock::duration>(stamp-std::filesystem::file_time_type::clock::now()+std::chrono::system_clock::now());
    auto time=std::chrono::system_clock::to_time_t(converted);tm local{};localtime_s(&local,&time);char text[48]{};strftime(text,sizeof(text),"%d.%m.%Y  %H:%M",&local);return text;
}
unsigned long long ConfigTime(const std::string& name,bool modified){
    WIN32_FILE_ATTRIBUTE_DATA data{};if(!GetFileAttributesExW(ConfigPath(name).c_str(),GetFileExInfoStandard,&data))return 0;
    auto t=modified?data.ftLastWriteTime:data.ftCreationTime;return (static_cast<unsigned long long>(t.dwHighDateTime)<<32)|t.dwLowDateTime;
}
void Configs() {
    const char* sorts[]={"Newest","Last modified","Alphabetically"};configSort=ImClamp(configSort,0,2);
    if(Button("config-sort",sorts[configSort],ImVec2(212,82),ImVec2(150,27)))ImGui::OpenPopup("config-sort-list");
    if(ImGui::BeginPopup("config-sort-list")){for(int i=0;i<3;++i)if(ImGui::Selectable(sorts[i],configSort==i))configSort=i;ImGui::EndPopup();}
    scaled::SetCursorScreenPos(base+ImVec2(516,82));scaled::SetNextItemWidth(187);ImGui::InputTextWithHint("##new-config","Config name",pageFilter,sizeof(pageFilter));
    if(Button("config-create","Create",ImVec2(716,82),ImVec2(100,27))&&pageFilter[0]){strncpy_s(configName,pageFilter,_TRUNCATE);Save();pageFilter[0]=0;}
    std::vector<std::string> order=configs;
    if(configSort==2)std::sort(order.begin(),order.end(),[](const auto& a,const auto& b){return Lower(a)<Lower(b);});
    else std::stable_sort(order.begin(),order.end(),[](const auto& a,const auto& b){return ConfigTime(a,configSort==1)>ConfigTime(b,configSort==1);});
    scaled::SetCursorScreenPos(base+ImVec2(212,124));scaled::BeginChild("config-cards",ImVec2(604,382),0,ImGuiWindowFlags_NoBackground);
    auto oldDraw=draw;draw=UiDraw(ImGui::GetWindowDrawList());auto oldBase=base;float y=124-ImGui::GetScrollY()/space.scale;
    for(auto& name:order){ImGui::PushID(name.c_str());
        draw->AddRectFilled(base+ImVec2(212,y),base+ImVec2(816,y+77),P(12),6);draw->AddRect(base+ImVec2(212,y),base+ImVec2(816,y+77),P(11),6);
        Icon(ImVec2(230,y+16),0xf15b,accent,16);draw->PushClipRect(base+ImVec2(255,y+7),base+ImVec2(550,y+37),true);Text(ImVec2(255,y+15),name.c_str(),white);draw->PopClipRect();
        Text(ImVec2(255,y+43),ConfigDate(name).c_str(),muted,12);
        if(name==configName)draw->AddCircleFilled(base+ImVec2(238,y+52),3,accent);
        if(Button("load","Load",ImVec2(562,y+23),ImVec2(66,28))){strncpy_s(configName,name.c_str(),_TRUNCATE);Load();}
        if(Button("save","Save",ImVec2(638,y+23),ImVec2(66,28))){strncpy_s(configName,name.c_str(),_TRUNCATE);Save();}
        if(Button("more","...",ImVec2(716,y+23),ImVec2(78,28)))ImGui::OpenPopup("config-actions");
        if(ImGui::BeginPopup("config-actions")){
            if(ImGui::Selectable("Duplicate")){
                std::string copy=name.substr(0,55)+" copy";int suffix=2;while(std::find(configs.begin(),configs.end(),copy)!=configs.end())copy=name.substr(0,50)+" copy "+std::to_string(suffix++);
                std::ifstream input(ConfigPath(name),std::ios::binary);std::string header;
                if(input&&std::getline(input,header)){std::ostringstream output;output<<"@name "<<std::quoted(copy)<<'\n'<<input.rdbuf();if(AtomicWrite(ConfigPath(copy),output.str())){configs.push_back(copy);status="Copied";}else status="Copy failed";}else status="Save this config first";
            }
            if(ImGui::Selectable("Delete")){strncpy_s(configName,name.c_str(),_TRUNCATE);DeleteConfig();}
            ImGui::EndPopup();
        }
        y+=89;ImGui::PopID();
    }
    scaled::SetCursorScreenPos(base+ImVec2(214,y+2));scaled::Dummy(ImVec2(1,1));base=oldBase;draw=oldDraw;ImGui::EndChild();
    if(!status.empty())Text(ImVec2(227,520),status.c_str(),muted,12);
}
void AboutContent(){
    Text(ImVec2(24,103),"INHOOK",white,30,resources::logo);
    Text(ImVec2(24,155),"Interface",muted,12);
    Text(ImVec2(24,180),"DirectX 11",text);
}
void Settings() {
    auto viewport=ImGui::GetIO().DisplaySize;
    float x=ImClamp(base.x+844*space.scale,0.f,ImMax(0.f,viewport.x-368*space.scale));
    ImGui::SetNextWindowPos({x,ImClamp(base.y+76*space.scale,0.f,ImMax(0.f,viewport.y-438*space.scale))},ImGuiCond_Appearing);
    scaled::SetNextWindowSize(ImVec2(360,430));
    if(!ImGui::BeginPopup("settings",ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse))return;
    auto previous=base;auto* old=draw;base=ImGui::GetWindowPos();draw=UiDraw(ImGui::GetWindowDrawList());
    Text(ImVec2(24,20),"INHOOK",white,21,resources::logo);
    if(wantedSettingsPage>=0){settingsPage=wantedSettingsPage;wantedSettingsPage=-1;}
    if(Button("settings-general","Settings",ImVec2(24,60),ImVec2(148,29)))settingsPage=0;
    if(Button("settings-about","About",ImVec2(184,60),ImVec2(148,29)))settingsPage=1;
    draw->AddLine(base+ImVec2(settingsPage?184:24,90),base+ImVec2(settingsPage?332:172,90),accent,2);
    if(settingsPage==0){
        Card(12,128,336,"General",{T("settings_main_auto_save",true),D("settings_main_menu_scale","Auto|75%|100%|125%|150%|175%|200%"),D("settings_main_esp_scale","Auto|75%|100%|125%|150%|175%|200%")});
        Row speed=S("settings_main_animation_speed",1,20,10);speed.divisor=10;speed.format="%.1f";
        Card(12,276,336,"Appearance",{speed});
        Text(ImVec2(27,336),"Style",white);
        for(int i=0;i<3;++i){ImGui::PushID(i);ImVec2 q(244+i*32.f,343);if(Hit("style",q-ImVec2(11,11),ImVec2(22,22)))ApplyPalette(i);ImGui::PopID();draw->AddCircleFilled(base+q,8,palettes[i][19]);if(themeIndex==i)draw->AddCircle(base+q,11,palettes[i][19],20);}
    }else AboutContent();
    base=previous;draw=old;ImGui::EndPopup();
}

Row GameRow(Row row,unsigned id){row.originalId=0xf0000+id;return row;}
Row GameToggle(const char* label,unsigned id,bool initial=true){return GameRow(T(label,initial),id);}
Row GameBind(const char* label,unsigned id,int key=0){Row row{};row.type=Keybind;row.key=label;row.initial=key;return GameRow(row,id);}
Row GameMode(const char* label,unsigned id,int initial=0){auto row=D(label,"Always|Hold|Toggle|Inverse hold");row.initial=initial;return GameRow(row,id);}
#include "GameMenu.inc"
void EspPreviewPanel(){
    auto options=gui::EspOptions();if(!options.espPreview||tab!=3||playerPage==2)return;
    auto screen=ImGui::GetIO().DisplaySize;float width=310*space.scale,height=480*space.scale;
    ImGui::SetNextWindowPos({ImClamp(base.x+844*space.scale,0.f,ImMax(0.f,screen.x-width-8)),ImClamp(base.y,0.f,ImMax(0.f,screen.y-height-8))});
    ImGui::SetNextWindowSize({width,height});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(12,12));
    if(ImGui::Begin("##esp-preview",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoScrollWithMouse|ImGuiWindowFlags_NoScrollbar)){
        auto pos=ImGui::GetWindowPos();auto* dl=ImGui::GetWindowDrawList();
        dl->AddText({pos.x+15*space.scale,pos.y+13*space.scale},white,"ESP PREVIEW");
        ImVec2 canvas{pos.x+8*space.scale,pos.y+42*space.scale},canvasSize{width-16*space.scale,height-60*space.scale};
        dl->PushClipRect(canvas,{canvas.x+canvasSize.x,canvas.y+canvasSize.y},true);
        float dt=ImClamp(ImGui::GetIO().DeltaTime,0.f,.1f);
        if(options.previewYaw!=previewSetting){previewTarget=float(options.previewYaw);previewSetting=options.previewYaw;previewVelocity=0;}
        bool rotating=ImGui::IsWindowHovered()&&ImGui::IsMouseDragging(1);
        if(rotating){float movement=ImGui::GetIO().MouseDelta.x*.65f;previewTarget+=movement;previewVelocity=dt>0?movement/dt:0;ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);}
        else {previewTarget+=previewVelocity*dt;previewVelocity*=expf(-9.f*dt);}
        previewYaw+=(previewTarget-previewYaw)*(1-expf(-24.f*dt));
        if(ImGui::IsMouseReleased(1)){previewSetting=int(std::remainder(previewTarget,360.f));State(GameRow(S("Preview rotation",-180,180,25),201)).number=previewSetting;}
        scp::DrawEspPreview(dl,canvas,canvasSize,options,previewYaw);dl->PopClipRect();
        dl->AddText({pos.x+15*space.scale,pos.y+height-18*space.scale},muted,"RMB + drag to rotate");
        // Drag the top/bottom/side labels; drop position changes real overlay anchors.
        static int dragging=-1;auto mouse=ImGui::GetIO().MousePos;
        float cx=canvas.x+canvasSize.x*.5f,feet=canvas.y+canvasSize.y*.82f,top=feet-canvasSize.y*.68f,boxWidth=(feet-top)*.43f*options.boxWidth*.01f;
        auto labelAt=[&](int anchor){return ImVec2(anchor==2?cx-boxWidth*.5f-45:anchor==3?cx+boxWidth*.5f+45:cx,anchor==0?top-16:anchor==1?feet+8:(top+feet)*.5f);};
        auto name=labelAt(options.nameAnchor),info=labelAt(options.infoAnchor);
        if(ImGui::IsMouseClicked(0)){
            if(fabsf(mouse.x-name.x)<48*space.scale&&fabsf(mouse.y-name.y)<14*space.scale)dragging=0;
            else if(fabsf(mouse.x-info.x)<90*space.scale&&fabsf(mouse.y-info.y)<14*space.scale)dragging=1;
            else if(mouse.y>top&&mouse.y<feet&&fabsf(mouse.x-(options.healthSide?cx+boxWidth*.5f+5:cx-boxWidth*.5f-5))<8*space.scale)dragging=2;
        }
        if(dragging>=0){ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
            if(ImGui::IsMouseReleased(0)){float dx=(mouse.x-cx)/(boxWidth*.5f+20),dy=(mouse.y-(top+feet)*.5f)/((feet-top)*.5f+20);int anchor=fabsf(dx)>fabsf(dy)?(dx<0?2:3):(dy<0?0:1);
                if(dragging==2)State(GameRow(D("HP side",""),204)).choice=mouse.x<cx?0:1;
                else State(GameRow(D(dragging?"Info position":"Name position",""),dragging?203:202)).choice=anchor;
                dragging=-1;
            }
        }

    }ImGui::End();ImGui::PopStyleVar();
}
float GamePage(bool binds){
 if(binds){
  Card(212,118,292,"Display binds",{GameBind("ESP key",20),GameMode("ESP mode",21),GameBind("Skeleton key",22),GameMode("Skeleton mode",23),GameBind("Panic key",108,ImGuiKey_Pause)});
  Card(524,118,292,"Action binds",{GameBind("Aim key",100,ImGuiKey_MouseRight),GameMode("Aim mode",101,1),GameBind("Trigger key",102,ImGuiKey_MouseX1),GameMode("Trigger mode",103,1),GameBind("Freecam key",104,ImGuiKey_F6),GameMode("Freecam mode",105,2),GameBind("Bunnyhop key",106,ImGuiKey_Space),GameMode("Bunnyhop mode",107,1)});


  return 520;
 }
 Card(212,118,292,"Player ESP",{GameToggle("Enable ESP",0),GameToggle("Bounding boxes",1),GameToggle("Player names",2),GameToggle("Player roles",3),GameToggle("Distance",4),GameToggle("Skeleton",5),GameRow(S("Maximum distance",1,1000,200," m"),6)});
 Row color{};color.type=Color;color.key="ESP color";
 Card(524,118,292,"Display",{GameToggle("Health text",14),GameToggle("Health bar",15),GameRow(D("Box style","Full|Corners"),137),GameRow(S("Box width",50,220,140,"%"),210),GameRow(S("Text size",10,20,14," px"),134),GameRow(S("Skeleton thickness",1,4,1," px"),9),GameToggle("Limit player names",135,false),GameRow(S("Name distance",10,500,80," m"),136)});
 return 520;
}

#include "Persistence.inc"
}
namespace gui {
scp::Options EspOptions(){
 scp::Options o;
 o.enabled=State(GameToggle("Enable ESP",0)).on;
 o.boxes=State(GameToggle("Bounding boxes",1)).on;
 o.names=State(GameToggle("Player names",2)).on;
 o.roles=State(GameToggle("Player roles",3)).on;
 o.distance=State(GameToggle("Distance",4)).on;
 o.skeleton=State(GameToggle("Skeleton",5)).on;
 o.maxDistance=ImClamp(State(GameRow(S("Maximum distance",1,1000,200),6)).number,1,1000);
 o.roleColors=State(GameToggle("Role colors",7)).on;
 Row color{};color.type=Color;color.key="ESP color";auto& c=State(GameRow(color,8));std::copy(c.color,c.color+4,o.color);
 o.thickness=ImClamp(State(GameRow(S("Skeleton thickness",1,4,1),9)).number,1,4);
 o.hotkeys=State(GameToggle("Hotkeys window",10)).on;o.watermark=State(GameToggle("Watermark",11)).on;
 o.playerList=false;o.spectators=State(GameToggle("Spectators window",13)).on;
 o.esp={State(GameBind("ESP key",20)).number,ImClamp(State(GameMode("ESP mode",21)).choice,0,3)};
 o.bones={State(GameBind("Skeleton key",22)).number,ImClamp(State(GameMode("Skeleton mode",23)).choice,0,3)};
 ReadFeatureOptions(o);
 return o;
}
int TestPersistence(std::ostream& log){
 int failures=0;auto check=[&](bool ok,const char* label){log<<(ok?"PASS ":"FAIL ")<<label<<'\n';failures+=!ok;};
 auto originalValues=values;auto originalActive=activeConfig;std::string originalName=configName;
 strcpy_s(configName,"audit-profile");State(GameToggle("Item ESP",30,false)).on=true;
 State(GameToggle("Player chams",170,false)).on=true;State(GameToggle("Item icons",190)).on=false;State(GameColor("Visible players",175,IM_COL32_WHITE)).color[0]=.34f;State(GameRow(D("Name position",""),202)).choice=2;Save();
 check(status=="Saved","named config save succeeds");
 State(GameToggle("Item ESP",30,false)).on=false;State(GameToggle("Player chams",170,false)).on=false;State(GameToggle("Item icons",190)).on=true;State(GameColor("Visible players",175,IM_COL32_WHITE)).color[0]=0;State(GameRow(D("Name position",""),202)).choice=0;
 Load();check(EspOptions().items,"named config restores game options");
 auto visual=EspOptions();check(visual.chamsPlayers&&!visual.itemIcons&&fabsf(visual.chamsColors[0][0]-.34f)<.0001f&&visual.nameAnchor==2,"chams color, icon visibility and dragged ESP positions survive config roundtrip");
 auto before=SerializeValues();auto bad=ConfigPath("audit-broken");
 AtomicWrite(bad,"@name \"audit-broken\"\n@ui-version 2\n\"original/983070\" 0 0\n");
 const std::string badName="audit-broken";check(!ReadState(bad,&badName)&&SerializeValues()==before,"truncated config leaves all active state unchanged");
 AtomicWrite(bad,"@name \"audit-broken\"\ngarbage\n");check(!ReadState(bad,&badName)&&SerializeValues()==before,"invalid config rejected without partial load");
 auto previousMask=OverlayMask();SetOverlayMask(0);check(!EspOptions().watermark&&!EspOptions().hotkeys&&!EspOptions().spectators,"overlay visibility has one source of truth");SetOverlayMask(7);check(OverlayMask()==7&&EspOptions().watermark,"overlay toggles can re-enable every window");SetOverlayMask(previousMask);
 strcpy_s(configName,"does-not-exist");Load();check(status=="Config not found"&&activeConfig=="audit-profile"&&std::string(ActiveConfigName())=="audit-profile","failed load preserves actual active profile name");
 // A failed named save must not create a ghost entry or change active profile.
 auto blocked=ConfigPath("audit-blocked");std::error_code error;std::filesystem::create_directory(blocked,error);int count=int(configs.size());strcpy_s(configName,"audit-blocked");Save();
 check(status=="Save failed"&&activeConfig=="audit-profile"&&int(configs.size())==count,"failed save preserves active profile and config list");
 values=originalValues;activeConfig=originalActive;strncpy_s(configName,originalName.c_str(),_TRUNCATE);return failures;
}
const char* ActiveConfigName(){return activeConfig.c_str();}
float MenuScale(){return ResolveScale(State(D("settings_main_menu_scale","")).choice);}
float OverlayScale(){return ResolveScale(State(D("settings_main_esp_scale","")).choice);}
void SetScaleChoices(int menu,int overlay){State(D("settings_main_menu_scale","")).choice=ImClamp(menu,0,6);State(D("settings_main_esp_scale","")).choice=ImClamp(overlay,0,6);}
bool UpdateTransitions(bool visible){menuAlpha=recovered_animation::Approach(menuAlpha,visible,20.f,ImGui::GetIO().DeltaTime,AnimationSpeed());return menuAlpha>0;}
float MenuOpacity(){return menuAlpha;}
void LoadPersistentState(){LoadPersistent();}
void PersistState(bool visible,bool force){TickPersistence(visible,force);}
void ResetPersistenceBaseline(){TrackCurrent();}
int CurrentTab(){return tab;}
void SelectTab(int value){tab=value==2||value==3||value==4||value==6||value==8?value:3;}
void SelectTheme(int value){ApplyPalette(value);}
void OpenPanel(int panel){if(panel>=0&&panel<2){requestedPanel=panel;wantedSettingsPage=panel;}}
std::size_t StringCount(){return strings.size();}
std::size_t RecoveredNodeCount(){return originalNodes.size();}
int WeaponGroupCount(){return int(Split(weaponGroups).size());}
void Reset(){animationPage=-1;pageReveal=1;sidebarY=90;previewYaw=previewTarget=25;previewVelocity=0;previewSetting=25;hoverAnimations.clear();ResetPersistenceTracker();menuAlpha=1;space.scale=space.alpha=1;demo_overlays::Reset();values.clear();animations.clear();weaponByPage[0]=weaponByPage[1]=0;tab=3;weapon=0;searchTarget=pendingPopup=0;playerPage=0;worldView=mainView=0;status.clear();scripts.clear();configs={"Global"};snapshots.clear();inventoryItems.clear();themeIndex=1;strcpy_s(configName,"Global");settingsPage=0;search[0]=0;requestedPanel=wantedSettingsPage=-1;}
float AnimationValue(unsigned id){auto node=originalNodes.find(id);if(node==originalNodes.end())return -1;auto i=animations.find(std::to_string(id)+node->second.row.key);return i==animations.end()?-1:i->second;}
int ProfileSelection(){return weapon;}
int ScriptCount(){return 0;}
int LoadedScriptCount(){return 0;}
int ConfigCount(){return int(configs.size());}
int ChatLineCount(){return 0;}
int SettingsSelection(){return settingsPage;}
void SetSearchText(const char* value){strncpy_s(search,value?value:"",_TRUNCATE);}
float AnimationSpeed(){return ImClamp(State(S("settings_main_animation_speed",1,20,10)).number/10.f,.1f,2.f);}
ImU32 PaletteColor(int index){return P(ImClamp(index,0,44));}
unsigned OverlayMask(){return (State(GameToggle("Watermark",11)).on?1u:0)|(State(GameToggle("Hotkeys window",10)).on?2u:0)|(State(GameToggle("Spectators window",13)).on?4u:0);}
void SetOverlayMask(unsigned mask){State(GameToggle("Watermark",11)).on=(mask&1)!=0;State(GameToggle("Hotkeys window",10)).on=(mask&2)!=0;State(GameToggle("Spectators window",13)).on=(mask&4)!=0;}
void SetWatermarkVisible(bool value){auto mask=OverlayMask();SetOverlayMask(value?mask|1u:mask&~1u);}
bool IsWatermarkVisible(){return (OverlayMask()&1u)!=0;}
const char* WatermarkDemoText(){return "IH";}
void RenderWatermark(bool menuVisible){
 auto saved=ImGui::GetStyle();float scale=OverlayScale();ImGui::GetStyle().ScaleAllSizes(scale);ImGui::PushFont(resources::body,16*scale);
 demo_overlays::Render(menuVisible,OverlayMask());ImGui::PopFont();ImGui::GetStyle()=saved;
}
void Render(bool interactive) {
    ApplyPalette(themeIndex);
    space.scale=MenuScale();space.alpha=menuAlpha;
    ImGuiStyle savedStyle=ImGui::GetStyle();ImGui::GetStyle().ScaleAllSizes(space.scale);ImGui::GetStyle().Alpha*=menuAlpha;
    ImGui::PushFont(resources::body,16*space.scale);
    ui_trace::items.clear();
    const float windowHeight=recovered_layout::WindowTargetHeight();
    const float sidebarWidth=174.f;
    scaled::SetNextWindowSize(ImVec2(original_metrics::WindowWidth,windowHeight),ImGuiCond_Always);
    ImGui::SetNextWindowPos(ImVec2(60,80),ImGuiCond_FirstUseEver);
    ImGui::Begin("INHOOK",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoNavInputs|(interactive?0:ImGuiWindowFlags_NoInputs));
    if(!interactive)ImGui::BeginDisabled();
    base=ImGui::GetWindowPos();draw=UiDraw(ImGui::GetWindowDrawList());
    if(requestedPanel>=0){ImGui::OpenPopup("settings");requestedPanel=-1;}
    draw->AddRectFilled(base,base+ImVec2(835,windowHeight),P(9),8);
    draw->AddRectFilled(base,base+ImVec2(sidebarWidth,windowHeight),P(6),8,ImDrawFlags_RoundCornersLeft);
    draw->AddLine(base+ImVec2(sidebarWidth,0),base+ImVec2(sidebarWidth,windowHeight),P(11));
    draw->AddLine(base+ImVec2(sidebarWidth,70),base+ImVec2(836,70),P(35));
    // Original_LogoText (0x41CB0090): two cyan offset layers and the foreground glyphs.
    float logoX=(sidebarWidth-resources::logo->CalcTextSizeA(original_metrics::LogoFont,10000,0,"INHOOK").x)/2;
    Text(ImVec2(logoX-.5f,20.5f),"INHOOK",P(44),original_metrics::LogoFont,resources::logo);
    ImVec4 logoShadow=ImGui::ColorConvertU32ToFloat4(P(44));logoShadow.w*=.5f;
    Text(ImVec2(logoX-1,19.5f),"INHOOK",ImGui::ColorConvertFloat4ToU32(logoShadow),original_metrics::LogoFont,resources::logo);
    Text(ImVec2(logoX,20),"INHOOK",P(5),original_metrics::LogoFont,resources::logo);
    Text(ImVec2(20,73),"Visuals",muted,original_metrics::HeadingFont,resources::heading);
    Text(ImVec2(20,183),"Gameplay",muted,original_metrics::HeadingFont,resources::heading);
    Text(ImVec2(20,293),"Preferences",muted,original_metrics::HeadingFont,resources::heading);
    const int pages[]={3,4,2,6,8};const char* tabs[]={"Players","World","Aim / Weapon","Main","Configs"};
    const float ys[]={90,125,200,235,310};
    float targetY=90;for(int n=0;n<5;++n)if(tab==pages[n])targetY=ys[n];
    sidebarY+=(targetY-sidebarY)*(1-expf(-20.f*ImGui::GetIO().DeltaTime*AnimationSpeed()));
    draw->AddRectFilled(base+ImVec2(10,sidebarY),base+ImVec2(sidebarWidth-11,sidebarY+30),C(5,53,76),9);
    for(int n=0;n<5;++n){int i=pages[n];ImGui::PushID(i);
        if(Hit("tab",ImVec2(10,ys[n]),ImVec2(sidebarWidth-21,30),"tab",tabs[n])){gui::SelectTab(i);status.clear();}
        if(tab!=i&&ImGui::IsItemHovered())draw->AddRectFilled(base+ImVec2(10,ys[n]),base+ImVec2(sidebarWidth-11,ys[n]+30),P(11),9);
        Icon(ImVec2(23,ys[n]+8),originalNodes.at(pageIds[i]).icon);Text(ImVec2(50,ys[n]+8),tabs[n],white);ImGui::PopID();
    }
    if(Button("save","Save",ImVec2(212,21),ImVec2(100,29)))Save(); Icon(ImVec2(232,28),0xf0c7,text,13);
    // Keep the label clear of the save icon.
    draw->AddRectFilled(base+ImVec2(247,23),base+ImVec2(298,47),P(13));Text(ImVec2(260,29),"Save");
    if(tab==3){
        const char* views[]={"ESP","Player list","Keybinds","Appearance","Chams"};playerPage=ImClamp(playerPage,0,4);
        if(Button("player-tools",views[playerPage],ImVec2(327,21),ImVec2(192,29)))ImGui::OpenPopup("player-tools");
        ui_trace::Add("Player tools","toolbar",space.Map(base+ImVec2(327,21)),space.Map(base+ImVec2(519,50)));
        scaled::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(8,6));
        if(ImGui::BeginPopup("player-tools")){for(int i=0;i<5;++i){auto pos=ImGui::GetCursorScreenPos();if(ImGui::Selectable(views[i],playerPage==i))playerPage=i;ui_trace::Add(views[i],"player-view",pos,ImGui::GetItemRectMax());}ImGui::EndPopup();}ImGui::PopStyleVar();
    }
    if(tab==4){
        const char* names[]={"Items","Filters","Navigation","Visuals","Item display"};
        int& choice=worldView;int count=5;
        if(Button("game-section",names[choice],ImVec2(327,21),ImVec2(192,29)))ImGui::OpenPopup("game-section");
        scaled::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(8,6));if(ImGui::BeginPopup("game-section")){
            for(int i=0;i<count;++i)if(ImGui::Selectable(names[i],choice==i))choice=i;ImGui::EndPopup();
        }ImGui::PopStyleVar();
    }
    if(Hit("settings",ImVec2(758,20),ImVec2(26,30),"toolbar","Settings"))ImGui::OpenPopup("settings");Icon(ImVec2(764,28),0xf013);
    ImGui::PushID(tab);
    scaled::SetCursorScreenPos(base+ImVec2(202,78));
    const bool fixedPage=tab==4||tab==6||tab==2;
    ImGuiWindowFlags contentFlags=ImGuiWindowFlags_NoBackground;
    if(fixedPage)contentFlags|=ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse|ImGuiWindowFlags_NoNavInputs;
    scaled::BeginChild("content-scroll",ImVec2(624,original_metrics::WindowHeight-92),0,contentFlags);
    if(fixedPage)ImGui::SetScrollY(0);
    ImVec2 savedBase=base;auto* savedDraw=draw;base.y-=ImGui::GetScrollY();draw=UiDraw(ImGui::GetWindowDrawList());
    int pageKey=tab*100+(tab==3?playerPage:tab==4?worldView:tab==6?mainView:0);
    if(animationPage!=pageKey){pageReveal=animationPage<0?1.f:0.f;animationPage=pageKey;}
    pageReveal=recovered_animation::Approach(pageReveal,true,16,ImGui::GetIO().DeltaTime,AnimationSpeed());
    int contentStart=ImGui::GetWindowDrawList()->VtxBuffer.Size;
    float end=500;
    if(tab==3){
        if(playerPage==4)end=ChamsPage();
        else if(playerPage==3){
            Card(212,118,292,"Colors",{GameToggle("Role colors",7),GameColor("ESP color",8,IM_COL32(0,174,232,255)),GameColor("SCP",140,IM_COL32(255,101,122,255)),GameColor("MTF / Guard",141,IM_COL32(101,201,255,255)),GameColor("Chaos",142,IM_COL32(118,219,133,255)),GameColor("Class-D",143,IM_COL32(255,181,107,255)),GameColor("Scientist",144,IM_COL32(255,237,145,255)),GameColor("Other roles",145,IM_COL32(217,226,240,255))});
            Card(524,118,292,"Windows",{GameToggle("Watermark",11),GameToggle("Hotkeys window",10),GameToggle("Spectators window",13),GameToggle("ESP preview",200),GameRow(S("Preview rotation",-180,180,25," deg"),201),GameRow(D("Name position","Top|Bottom|Left|Right"),202),[](){auto r=GameRow(D("Info position","Top|Bottom|Left|Right"),203);r.initial=1;return r;}(),GameRow(D("HP side","Left|Right"),204)});end=520;
        }else if(playerPage==0||playerPage==2)end=GamePage(playerPage==2);
        else {
            Card(212,118,292,"Windows",{GameToggle("Spectators window",13)});
            scaled::SetCursorScreenPos(base+ImVec2(227,212));
            scaled::BeginChild("roster-area",ImVec2(574,350),0,ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoScrollbar);
            scp::RenderPlayerList(245*space.scale);ImGui::EndChild();end=565;
        }
    }else if(tab==4)end=WorldFeaturesPage();else if(tab==2)end=AimFeaturesPage();else if(tab==6)end=UtilityFeaturesPage();else if(tab==8)Configs();
    scaled::SetCursorScreenPos(base+ImVec2(810,fixedPage?end-37:end));scaled::Dummy(ImVec2(1,1));
    // Animate geometry after layout so hit regions and scrolling stay stable.
    auto* contentDraw=ImGui::GetWindowDrawList();float revealAlpha=.3f+.7f*pageReveal,slide=(1-pageReveal)*7.f*space.scale;
    for(int v=contentStart;v<contentDraw->VtxBuffer.Size;++v){auto& vertex=contentDraw->VtxBuffer[v];vertex.pos.x+=slide;unsigned alpha=(vertex.col>>IM_COL32_A_SHIFT)&255;vertex.col=(vertex.col&~IM_COL32_A_MASK)|(ImU32(alpha*revealAlpha)<<IM_COL32_A_SHIFT);}
    base=savedBase;draw=savedDraw;ImGui::EndChild();
    ImGui::PopID();
    scaled::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(12,10));Settings();ImGui::PopStyleVar();

    scaled::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(14,14));
    ImGui::PopStyleVar();if(!interactive)ImGui::EndDisabled();ImGui::End();
    if(interactive)EspPreviewPanel();
    ImGui::PopFont();ImGui::GetStyle()=savedStyle;if(!interactive)ui_trace::items.clear();
}
}
