#define IMGUI_DEFINE_MATH_OPERATORS
#include "Overlays.h"
#include "gui.h"
#include "RecoveredAnimation.h"
#include "UiTransform.h"
#include "imgui_internal.h"
#include "../src/Resources.h"
#include "../src/RecoveredBlur.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <map>
#include <windows.h>
namespace {
overlays::Options options;
overlays::Snapshot snapshot;
overlays::LiveFrame live;
std::map<unsigned,float> liveSpecAlpha;
std::map<std::string,float> liveHotAlpha;
// Recovered base window: 0x413D9FE0, renderer 0x4152B8A0.
constexpr float px=7,py=3,headingSize=14,rowSize=16,headerHeight=20,spacing=10;
float hotWidth=170,specWidth=170;
ImVec2 hotPos(960,260),specPos(960,440),watermarkPos(0,0);
bool positioned=false;
ImVec2 dragOffset{};
int dragging=-1;
ImVec2 overlayOrigin;
ui_transform::Space space{1,1,&overlayOrigin};
ui_transform::DrawList scaledDraw;
ui_transform::DrawList* UiDraw(ImDrawList* raw,ImVec2 origin){overlayOrigin=origin;scaledDraw={raw,&space};return &scaledDraw;}
ImU32 Color(int index,float alpha=1){auto c=ImGui::ColorConvertU32ToFloat4(gui::PaletteColor(index));c.w*=alpha;return ImGui::ColorConvertFloat4ToU32(c);}
const char* Glyph(unsigned value){static char text[8][5]{};static unsigned i=0;char* str=text[(i++)%8];ImTextCharToUtf8(str,value);return str;}
float Width(const char* str,ImFont* f=resources::heading,float size=headingSize){return f->CalcTextSizeA(size,10000,0,str).x;}
void Text(ui_transform::DrawList* dl,ImVec2 pos,const char* str,ImFont* f,float size,ImU32 color){dl->AddText(f,size,pos,color,str);}
void Icon(ui_transform::DrawList* dl,ImVec2 pos,unsigned cp,ImU32 color,float size=14){Text(dl,pos,Glyph(cp),resources::icons,size,color);}
float IconWidth(unsigned cp){return Width(Glyph(cp),resources::icons);}
void Panel(ui_transform::DrawList* dl,ImVec2 a,ImVec2 b,float rounding,bool transparent,float alpha=1,float tint=1){
 recovered_blur::Rect(dl->raw,space.Map(a),space.Map(b),rounding*space.scale,alpha);
 if(!transparent){dl->AddRectFilled(a,b,Color(15,alpha*tint),rounding);dl->AddRect(a,b,Color(39,alpha),rounding);}
}
void Label(ui_transform::DrawList* dl,ImVec2 pos,const char* str,float alpha=1){
 Text(dl,pos-ImVec2(1,1),str,resources::heading,headingSize,Color(44,.5f*alpha));Text(dl,pos,str,resources::heading,headingSize,Color(2,alpha));
}
void Popup(int id){
 if(!ImGui::BeginPopupContextWindow("options",ImGuiPopupFlags_MouseButtonRight))return;
 if(id==0){
  const char* labels[]={"Nickname","Config","Latency","Framerate","Server IP","Current Time"};
  for(int i=0;i<6;++i)if(i!=2&&i!=4)ImGui::Checkbox(labels[i],&options.items[i]);
  ImGui::Separator();ImGui::Checkbox("Use 12h Format",&options.twelveHour);
  const char* anchors[]={"None","Upper-Left","Upper-Right","Bottom-Left","Bottom-Right"};
  ImGui::Combo("Lock To",&options.anchor,anchors,5);ImGui::Checkbox("Transparent",&options.watermarkTransparent);
 }else if(id==1){
  const char* styles[]={"Default","Inverted"};ImGui::Combo("Style",&options.hotkeyStyle,styles,2);
  ImGui::Checkbox("Right Aligned",&options.rightAligned);ImGui::Checkbox("Dynamic Header",&options.dynamicHeader);ImGui::Checkbox("Transparent",&options.hotkeysTransparent);
 }else{
  ImGui::Checkbox("Transparent",&options.spectatorsTransparent);
 }
 ImGui::EndPopup();
}
void Begin(int id,const char* name,ImVec2& pos,ImVec2 size,bool interactive){
 size=space.Size(size);const ImVec2 screen=ImGui::GetIO().DisplaySize;
 pos.x=ImClamp(pos.x,0.f,ImMax(0.f,screen.x-size.x));pos.y=ImClamp(pos.y,0.f,ImMax(0.f,screen.y-size.y));
 ImGui::SetNextWindowPos(pos,ImGuiCond_Always);ImGui::SetNextWindowSize(ImVec2(ImMax(1.f,size.x),ImMax(1.f,size.y)));
 auto flags=ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoNav|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoBringToFrontOnFocus;
 if(!interactive)flags|=ImGuiWindowFlags_NoInputs;
 ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0,0));ImGui::Begin(name,nullptr,flags);
 if(interactive&&ImGui::IsWindowHovered()&&!ImGui::IsAnyItemActive()&&ImGui::IsMouseClicked(0)){
  dragging=id;dragOffset=ImGui::GetIO().MousePos-pos;if(id==0)options.anchor=0;
 }
 if(dragging==id){if(!interactive||!ImGui::IsMouseDown(0))dragging=-1;else pos=ImGui::GetIO().MousePos-dragOffset;}
}
void End(int id,bool interactive){
 if(interactive){ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(12,10));Popup(id);ImGui::PopStyleVar();}
 ImGui::End();ImGui::PopStyleVar();
}
// Actual watermark draw: 0x415166B0; measurement: 0x4151E690.
void Watermark(bool interactive){
 const unsigned icons[]={0xf007,0xf013,0xf1da,0xf201,0xf041,0xf017};
 char fps[32]{},time[32]{};sprintf_s(fps,"%.0f fps",ImGui::GetIO().Framerate);
 SYSTEMTIME now{};GetLocalTime(&now);
 if(options.twelveHour)sprintf_s(time,"%02d:%02d:%02d %s",(now.wHour+11)%12+1,now.wMinute,now.wSecond,now.wHour>=12?"PM":"AM");
 else sprintf_s(time,"%02d:%02d:%02d",now.wHour,now.wMinute,now.wSecond);
 const char* data[]={live.nickname.c_str(),live.config.c_str(),"-- ms",fps,"--",time};
 const float logoWidth=Width("IH",resources::smallLogo)+px*2+1;
 float contentWidth=px*2;int count=0;
 for(int i=0;i<6;++i)if(options.items[i]&&(i!=2&&i!=4)){if(count++)contentWidth+=9;contentWidth+=IconWidth(icons[i])+4+Width(data[i]);}
 float gap=count?4.f:0.f;
 if(!count)contentWidth=0;
 ImVec2 size(logoWidth+gap+contentWidth,22);const auto screen=ImGui::GetIO().DisplaySize;
 if(options.anchor){bool right=options.anchor==2||options.anchor==4,bottom=options.anchor>=3;watermarkPos=ImVec2(right?screen.x-size.x*space.scale-5*space.scale:5*space.scale,bottom?screen.y-size.y*space.scale-5*space.scale:5*space.scale);}
 Begin(0,"##recovered-watermark",watermarkPos,size,interactive);auto pos=ImGui::GetWindowPos();auto* dl=UiDraw(ImGui::GetWindowDrawList(),pos);
 Panel(dl,pos,pos+ImVec2(logoWidth,size.y),8,options.watermarkTransparent);
 ImVec2 lp=pos+ImVec2(px,py+1);Text(dl,lp-ImVec2(1,1),"IH",resources::smallLogo,14,Color(44,.5f));Text(dl,lp,"IH",resources::smallLogo,14,Color(5));
 if(count){ImVec2 a=pos+ImVec2(logoWidth+gap,0);Panel(dl,a,pos+size,8,options.watermarkTransparent);float x=a.x+px;int seen=0;
  for(int i=0;i<6;++i)if(options.items[i]&&(i!=2&&i!=4)){if(seen++){dl->AddLine(ImVec2(x+4,pos.y+py),ImVec2(x+4,pos.y+size.y-py),Color(35));x+=9;}
   Icon(dl,ImVec2(x,pos.y+py+1),icons[i],Color(32));x+=IconWidth(icons[i])+4;
   Text(dl,ImVec2(x,pos.y+py+1),data[i],resources::heading,14,Color(2));x+=Width(data[i]);}
 }
 if(interactive&&options.build&&ImGui::IsWindowHovered())ImGui::SetTooltip(live.waiting?"Waiting for player data":"Internal SCP: SL");
 snapshot.watermarkPos=pos;snapshot.watermarkSize=space.Size(size);snapshot.watermarkItems=count;
 End(0,interactive);
}
float HeaderWidth(const char* title,unsigned glyph){return px*2+IconWidth(glyph)+4+1+5+Width(title);}
void Header(ui_transform::DrawList* dl,ImVec2 p,float width,const char* title,unsigned glyph,bool transparent){
 Panel(dl,p,p+ImVec2(width,headerHeight),8,transparent);
 Icon(dl,p+ImVec2(px,py),glyph,Color(2));float x=px+IconWidth(glyph)+4;
 dl->AddLine(p+ImVec2(x,py),p+ImVec2(x,headerHeight-py),Color(35));Label(dl,p+ImVec2(x+6,py),title);
}
void Bubble(ui_transform::DrawList* dl,ImVec2 p,const char* label,float alpha,bool transparent,float minimum=0){
 const float w=ImMax(minimum,Width(label,resources::body,rowSize)+8);
 Panel(dl,p,p+ImVec2(w,18),4,transparent,alpha,.3f);Text(dl,p+ImVec2(4,1),label,resources::body,rowSize,Color(2,alpha));
}
// Native spectator draw 0x41521790. Names/teams are demo fixtures; the avatar
// is the recovered generic PNG at nl.bin offset 0x00FA3338, never a game query.
void LiveHotkeys(bool interactive){
 float targetWidth=HeaderWidth("Hotkeys",0xe1c0),height=headerHeight+spacing;int count=0;
 float delta=ImMin(1.f,ImGui::GetIO().DeltaTime*15*gui::AnimationSpeed());
 for(size_t i=0;i<live.hotkeys.size();++i){auto& row=live.hotkeys[i];auto& a=liveHotAlpha[row.label];a+=((row.active?1.f:0.f)-a)*delta;
  if(i<4)snapshot.hotkeyAlpha[i]=a;
  if(a>.01f){targetWidth=ImMax(targetWidth,Width(row.label.c_str(),resources::body,rowSize)+Width(row.value.c_str(),resources::body,rowSize)+21);height+=(18+spacing)*a;++count;}}
 hotWidth+=(targetWidth-hotWidth)*delta;float w=ImMax(hotWidth,HeaderWidth("Hotkeys",0xe1c0));
 Begin(1,"##recovered-hotkeys",hotPos,ImVec2(w,height),interactive);auto pos=ImGui::GetWindowPos();auto* dl=UiDraw(ImGui::GetWindowDrawList(),pos);
 float hw=options.dynamicHeader?w:HeaderWidth("Hotkeys",0xe1c0);Header(dl,pos+ImVec2(options.rightAligned?w-hw:0,0),hw,"Hotkeys",0xe1c0,options.hotkeysTransparent);
 float y=headerHeight+spacing;
 for(auto& row:live.hotkeys){float a=liveHotAlpha[row.label];if(a<=.01f)continue;float slide=(1-a)*8;
  const char* left=options.hotkeyStyle?row.value.c_str():row.label.c_str();const char* right=options.hotkeyStyle?row.label.c_str():row.value.c_str();
  float lw=Width(left,resources::body,rowSize)+8,rw=Width(right,resources::body,rowSize)+8,x=options.rightAligned?w-lw-rw-5-slide:slide;
  Bubble(dl,pos+ImVec2(x,y),left,a,options.hotkeysTransparent);Bubble(dl,pos+ImVec2(x+lw+5,y),right,a,options.hotkeysTransparent);y+=(18+spacing)*a;
 }
 snapshot.hotkeysPos=pos;snapshot.hotkeysSize=space.Size(ImVec2(w,height));snapshot.hotkeyRows=count;End(1,interactive);
}
void LiveSpectators(bool interactive){
 float targetWidth=HeaderWidth("Spectators",0xf2a8),height=headerHeight+spacing;int count=0;
 float delta=ImMin(1.f,ImGui::GetIO().DeltaTime*15*gui::AnimationSpeed());
 std::map<unsigned,bool> current;for(auto& row:live.spectators)current[row.id]=true;
 for(auto it=liveSpecAlpha.begin();it!=liveSpecAlpha.end();){if(!current.count(it->first))it=liveSpecAlpha.erase(it);else ++it;}
 for(auto& row:live.spectators){auto& a=liveSpecAlpha[row.id];a=recovered_animation::Approach(a,true,15.f,ImGui::GetIO().DeltaTime,gui::AnimationSpeed());
  if(a>.01f){targetWidth=ImMax(targetWidth,27+Width(row.name.c_str(),resources::body,rowSize)+8);height+=(18+spacing)*a;++count;}}
 const char* empty="";
 if(live.spectators.empty()&&!interactive)return;
 specWidth+=(targetWidth-specWidth)*delta;float w=ImMax(specWidth,HeaderWidth("Spectators",0xf2a8));
 Begin(2,"##recovered-spectators",specPos,ImVec2(w,height),interactive);auto pos=ImGui::GetWindowPos();auto* dl=UiDraw(ImGui::GetWindowDrawList(),pos);
 Header(dl,pos,w,"Spectators",0xf2a8,options.spectatorsTransparent);
 float y=headerHeight+spacing;
 for(auto& row:live.spectators){float a=liveSpecAlpha[row.id];if(a<=.01f)continue;float slide=8*(1-a);ImVec2 p=pos+ImVec2(6+slide,y+1);
  if(resources::avatar)dl->AddImageRounded((ImTextureID)(intptr_t)resources::avatar,p,p+ImVec2(16,16),ImVec2(0,0),ImVec2(1,1),IM_COL32(255,255,255,int(255*a)),4);
  Bubble(dl,pos+ImVec2(27+slide,y),row.name.c_str(),a,options.spectatorsTransparent);
  if(interactive&&ImGui::IsMouseHoveringRect(space.Map(pos+ImVec2(0,y)),space.Map(pos+ImVec2(w,y+18))))ImGui::SetTooltip("Watching: %s",row.target.c_str());
  y+=(18+spacing)*a;
 }

 snapshot.spectatorsPos=pos;snapshot.spectatorsSize=space.Size(ImVec2(w,height));snapshot.spectatorRows=count;End(2,interactive);
}
void LiveTimers(bool interactive){
 static ImVec2 position(15,470);float w=HeaderWidth("Timers",0xf017),h=headerHeight+spacing;
 const auto& lines=live.timers;for(auto& text:lines){w=ImMax(w,Width(text.c_str(),resources::body,rowSize)+8);h+=18+spacing;}
 const char* empty=live.waiting?"Waiting for players":"No available timers";
 if(lines.empty()){w=ImMax(w,Width(empty,resources::body,rowSize)+8);h+=18+spacing;}
 Begin(3,"##recovered-timers",position,ImVec2(w,h),interactive);auto pos=ImGui::GetWindowPos();auto* dl=UiDraw(ImGui::GetWindowDrawList(),pos);
 Header(dl,pos,w,"Timers",0xf017,false);float y=headerHeight+spacing;
 for(auto& text:lines){Bubble(dl,pos+ImVec2(0,y),text.c_str(),1,false);y+=18+spacing;}
 if(lines.empty())Bubble(dl,pos+ImVec2(0,y),empty,.65f,false);
 ImGui::End();ImGui::PopStyleVar();
}
}
namespace overlays {
void SetLiveFrame(LiveFrame frame){live=std::move(frame);}
Options& Settings(){return options;}
const Snapshot& Inspect(){return snapshot;}
void Reset(){live=LiveFrame{};liveSpecAlpha.clear();liveHotAlpha.clear();options=Options{};positioned=false;hotWidth=specWidth=170;dragging=-1;}
Layout GetLayout(){return {hotPos,specPos,watermarkPos,positioned};}
void SetLayout(const Layout& v){hotPos=v.hotkeys;specPos=v.spectators;watermarkPos=v.watermark;positioned=v.positioned;}
void Render(bool interactive,unsigned mask){
 space.scale=gui::OverlayScale();snapshot={};if(!positioned){auto screen=ImGui::GetIO().DisplaySize;hotPos=ImVec2(screen.x-170*space.scale,screen.y*.245f);specPos=ImVec2(screen.x-155*space.scale,screen.y*.435f);positioned=true;}
 if(mask&1)Watermark(interactive);if(mask&2)LiveHotkeys(interactive);if(mask&4)LiveSpectators(interactive);if(mask&8)LiveTimers(interactive);
}
}
