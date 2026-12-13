#define IMGUI_DEFINE_MATH_OPERATORS
#include "DemoOverlays.h"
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
demo_overlays::Options options;
demo_overlays::Snapshot snapshot;
demo_overlays::LiveFrame live;
bool liveMode=false;
std::map<unsigned,float> liveSpecAlpha;
std::map<std::string,float> liveHotAlpha;
// Recovered base window: 0x413D9FE0, renderer 0x4152B8A0.
constexpr float px=7,py=3,headingSize=14,rowSize=16,headerHeight=20,spacing=10;
float clockTime=0,hotAlpha[4]{1,1,1,0},specAlpha[3]{1,1,0},hotWidth=170,specWidth=170;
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
// Extra entries below this separator control only the demo, not recovered settings.
void DemoControls(){
 ImGui::SeparatorText("Demonstration");
 ImGui::TextUnformatted("Synthetic data - no game telemetry");
 ImGui::Checkbox("Automatic sequence",&options.automatic);
 const char* stages[]={"Active","Switch","Empty","Full"};
 if(ImGui::Combo("Scene",&options.stage,stages,4))options.automatic=false;
 ImGui::Checkbox("Indicators (repository Lua)",&options.indicators);
}
void Popup(int id){
 if(!ImGui::BeginPopupContextWindow("options",ImGuiPopupFlags_MouseButtonRight))return;
 if(id==0){
  const char* labels[]={"Nickname","Config","Latency","Framerate","Server IP","Current Time"};
  for(int i=0;i<6;++i)if(!liveMode||(i!=2&&i!=4))ImGui::Checkbox(labels[i],&options.items[i]);
  ImGui::Separator();if(!liveMode)ImGui::Checkbox("Build",&options.build);ImGui::Checkbox("Use 12h Format",&options.twelveHour);
  const char* anchors[]={"None","Upper-Left","Upper-Right","Bottom-Left","Bottom-Right"};
  ImGui::Combo("Lock To",&options.anchor,anchors,5);ImGui::Checkbox("Transparent",&options.watermarkTransparent);
 }else if(id==1){
  const char* styles[]={"Default","Inverted"};ImGui::Combo("Style",&options.hotkeyStyle,styles,2);
  ImGui::Checkbox("Right Aligned",&options.rightAligned);ImGui::Checkbox("Dynamic Header",&options.dynamicHeader);ImGui::Checkbox("Transparent",&options.hotkeysTransparent);
 }else{
  if(!liveMode){ImGui::Checkbox("Show Enemies",&options.showEnemies);ImGui::Checkbox("Show Teammates",&options.showTeammates);}ImGui::Checkbox("Transparent",&options.spectatorsTransparent);
 }
 if(!liveMode)DemoControls();ImGui::EndPopup();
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
 const char* data[]={liveMode?live.nickname.c_str():"DEMO",liveMode?live.config.c_str():"Global",liveMode?"-- ms":"25 ms",liveMode?fps:"144 fps",liveMode?"--":"demo.local",liveMode?time:options.twelveHour?"12:00:00 PM":"12:00:00"};
 const float logoWidth=Width("IH",resources::smallLogo)+px*2+1;
 float contentWidth=px*2;int count=0;
 for(int i=0;i<6;++i)if(options.items[i]&&(!liveMode||(i!=2&&i!=4))){if(count++)contentWidth+=9;contentWidth+=IconWidth(icons[i])+4+Width(data[i]);}
 float gap=count?4.f:0.f;
 // Build toggle is recovered; its original build-label behavior is still
 // unresolved. This port uses it only for a clearly identified demo tooltip.
 if(!count)contentWidth=0;
 ImVec2 size(logoWidth+gap+contentWidth,22);const auto screen=ImGui::GetIO().DisplaySize;
 if(options.anchor){bool right=options.anchor==2||options.anchor==4,bottom=options.anchor>=3;watermarkPos=ImVec2(right?screen.x-size.x*space.scale-5*space.scale:5*space.scale,bottom?screen.y-size.y*space.scale-5*space.scale:5*space.scale);}
 Begin(0,"##recovered-watermark",watermarkPos,size,interactive);auto pos=ImGui::GetWindowPos();auto* dl=UiDraw(ImGui::GetWindowDrawList(),pos);
 Panel(dl,pos,pos+ImVec2(logoWidth,size.y),8,options.watermarkTransparent);
 ImVec2 lp=pos+ImVec2(px,py+1);Text(dl,lp-ImVec2(1,1),"IH",resources::smallLogo,14,Color(44,.5f));Text(dl,lp,"IH",resources::smallLogo,14,Color(5));
 if(count){ImVec2 a=pos+ImVec2(logoWidth+gap,0);Panel(dl,a,pos+size,8,options.watermarkTransparent);float x=a.x+px;int seen=0;
  for(int i=0;i<6;++i)if(options.items[i]&&(!liveMode||(i!=2&&i!=4))){if(seen++){dl->AddLine(ImVec2(x+4,pos.y+py),ImVec2(x+4,pos.y+size.y-py),Color(35));x+=9;}
   Icon(dl,ImVec2(x,pos.y+py+1),icons[i],Color(32));x+=IconWidth(icons[i])+4;
   Text(dl,ImVec2(x,pos.y+py+1),data[i],resources::heading,14,Color(2));x+=Width(data[i]);}
 }
 if(interactive&&options.build&&ImGui::IsWindowHovered())ImGui::SetTooltip(liveMode?(live.waiting?"Waiting for player data":"Internal SCP: SL"):"Demo build - original statistics are not collected");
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
void Hotkeys(bool interactive){
 const char* labels[]={"Double Tap","Hide Shots","Minimum Damage","Fake Duck"};
 const char* values[]={"[toggled]","[hold]","[65]","[hold]"};
 bool visible[4]={options.stage!=2,options.stage==0||options.stage==3,options.stage==0||options.stage==3,options.stage==1||options.stage==3};
 if(liveMode)for(int i=0;i<4;++i){
  bool exists=i<int(live.hotkeys.size());labels[i]=exists?live.hotkeys[i].label.c_str():"";
  values[i]=exists?live.hotkeys[i].value.c_str():"";visible[i]=exists&&live.hotkeys[i].active;
 }
 // Demo key input is never used for live feature states.
 if(!liveMode&&(GetAsyncKeyState(VK_SHIFT)&0x8000))visible[2]=true;
 if(!liveMode&&(GetAsyncKeyState(VK_MENU)&0x8000))visible[3]=true;
 float targetWidth=HeaderWidth("Hotkeys",0xe1c0),height=headerHeight+spacing;int count=0;
 const float delta=ImMin(1.f,ImGui::GetIO().DeltaTime*15*gui::AnimationSpeed());
 for(int i=0;i<4;++i){hotAlpha[i]+=((visible[i]?1.f:0.f)-hotAlpha[i])*delta;snapshot.hotkeyAlpha[i]=hotAlpha[i];if(hotAlpha[i]>.01f){targetWidth=ImMax(targetWidth,Width(labels[i],resources::body,rowSize)+Width(values[i],resources::body,rowSize)+16+5);height+=(18+spacing)*hotAlpha[i];++count;}}
 hotWidth+=(targetWidth-hotWidth)*delta;float w=ImMax(hotWidth,HeaderWidth("Hotkeys",0xe1c0));
 Begin(1,"##recovered-hotkeys",hotPos,ImVec2(w,height),interactive);auto pos=ImGui::GetWindowPos();auto* dl=UiDraw(ImGui::GetWindowDrawList(),pos);
 const float hw=options.dynamicHeader?w:HeaderWidth("Hotkeys",0xe1c0);
 Header(dl,pos+ImVec2(options.rightAligned?w-hw:0,0),hw,"Hotkeys",0xe1c0,options.hotkeysTransparent);
 float y=headerHeight+spacing;
 for(int i=0;i<4;++i)if(hotAlpha[i]>.01f){float a=hotAlpha[i],slide=(1-a)*8;const char* left=options.hotkeyStyle?values[i]:labels[i];const char* right=options.hotkeyStyle?labels[i]:values[i];
  float lw=Width(left,resources::body,rowSize)+8,rw=Width(right,resources::body,rowSize)+8;
  float x=options.rightAligned?w-lw-rw-5-slide:slide;
  Bubble(dl,pos+ImVec2(x,y),left,a,options.hotkeysTransparent);Bubble(dl,pos+ImVec2(x+lw+5,y),right,a,options.hotkeysTransparent);y+=(18+spacing)*a;}
 snapshot.hotkeysPos=pos;snapshot.hotkeysSize=space.Size(ImVec2(w,height));snapshot.hotkeyRows=count;End(1,interactive);
}
// Native spectator draw 0x41521790. Names/teams are demo fixtures; the avatar
// is the recovered generic PNG at nl.bin offset 0x00FA3338, never a game query.
void Spectators(bool interactive){
 const char* names[]={"demo_enemy","demo_teammate","demo_observer"};const bool enemy[]={true,false,true};
 const bool active[]={options.stage!=2,options.stage==0||options.stage==3,options.stage==1||options.stage==3};
 float targetWidth=HeaderWidth("Spectators",0xf2a8),height=headerHeight+spacing;int count=0;float delta=ImMin(1.f,ImGui::GetIO().DeltaTime*15*gui::AnimationSpeed());
 for(int i=0;i<3;++i){bool on=active[i]&&(enemy[i]?options.showEnemies:options.showTeammates);specAlpha[i]=recovered_animation::Approach(specAlpha[i],on,15.f,ImGui::GetIO().DeltaTime,gui::AnimationSpeed());snapshot.spectatorAlpha[i]=specAlpha[i];
  if(specAlpha[i]>.01f){targetWidth=ImMax(targetWidth,27+Width(names[i],resources::body,rowSize)+8);height+=(18+spacing)*specAlpha[i];++count;}}
 specWidth+=(targetWidth-specWidth)*delta;float w=ImMax(specWidth,HeaderWidth("Spectators",0xf2a8));
 Begin(2,"##recovered-spectators",specPos,ImVec2(w,height),interactive);auto pos=ImGui::GetWindowPos();auto* dl=UiDraw(ImGui::GetWindowDrawList(),pos);Header(dl,pos,w,"Spectators",0xf2a8,options.spectatorsTransparent);
 float y=headerHeight+spacing;
 for(int i=0;i<3;++i)if(specAlpha[i]>.01f){float a=specAlpha[i],slide=8*(1-a);ImVec2 p=pos+ImVec2(6+slide,y+1);
  if(resources::avatar)dl->AddImageRounded((ImTextureID)(intptr_t)resources::avatar,p,p+ImVec2(16,16),ImVec2(0,0),ImVec2(1,1),IM_COL32(255,255,255,int(255*a)),4);
  Bubble(dl,pos+ImVec2(27+slide,y),names[i],a,options.spectatorsTransparent);y+=(18+spacing)*a;}
 snapshot.spectatorsPos=pos;snapshot.spectatorsSize=space.Size(ImVec2(w,height));snapshot.spectatorRows=count;End(2,interactive);
}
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
void Indicators(){
 // Text-only branch of libraries/open_source/indicator.lua, not recovered
 // native .bin renderer. Calibri Bold 25; original x, y, colors and gradients.
 const char* labels[]={"DT","DMG 65","FAKE DUCK"};ImU32 colors[]={IM_COL32(162,198,31,255),IM_COL32(255,255,255,200),IM_COL32(252,243,105,255)};
 if(options.stage==2)return;float anchorY=ImGui::GetIO().DisplaySize.y*.75f;auto* dl=UiDraw(ImGui::GetBackgroundDrawList(),ImVec2(0,anchorY));auto* f=resources::indicator;float y=anchorY;
 int rows=options.stage==3?3:2;
 for(int i=0;i<rows;++i){ImVec2 ts=f->CalcTextSizeA(25,10000,0,labels[i]);float a=(colors[i]>>24)/255.f;ImU32 shade=IM_COL32(0,0,0,int(60*a)),zero=IM_COL32(0,0,0,0);
  dl->AddRectFilledMultiColor(ImVec2(10,y-ts.y*.2f),ImVec2(20+ts.x*.5f,y+ts.y*1.2f),zero,shade,shade,zero);
  dl->AddRectFilledMultiColor(ImVec2(20+ts.x*.5f,y-ts.y*.2f),ImVec2(30+ts.x,y+ts.y*1.2f),shade,zero,zero,shade);
  dl->AddText(f,25,ImVec2(20,y),colors[i],labels[i]);y-=ts.y*1.6f;++snapshot.indicatorRows;}
}
}
namespace demo_overlays {
void SetLiveFrame(LiveFrame frame){if(!liveMode){for(auto& a:hotAlpha)a=0;liveSpecAlpha.clear();liveHotAlpha.clear();}live=std::move(frame);liveMode=true;}
Options& Settings(){return options;}
const Snapshot& Inspect(){return snapshot;}
void Reset(){liveMode=false;live=LiveFrame{};liveSpecAlpha.clear();liveHotAlpha.clear();options=Options{};clockTime=0;positioned=false;hotWidth=specWidth=170;for(auto& a:hotAlpha)a=0;for(auto& a:specAlpha)a=0;dragging=-1;}
Layout GetLayout(){return {hotPos,specPos,watermarkPos,positioned};}
void SetLayout(const Layout& v){hotPos=v.hotkeys;specPos=v.spectators;watermarkPos=v.watermark;positioned=v.positioned;}
void SetStage(int stage){options.automatic=stage<0;if(stage>=0)options.stage=stage%4;clockTime=0;}
void NextStage(){SetStage((options.stage+1)%4);}
void Render(bool interactive,unsigned mask){
 space.scale=gui::OverlayScale();snapshot={};if(!positioned){auto screen=ImGui::GetIO().DisplaySize;hotPos=ImVec2(screen.x-170*space.scale,screen.y*.245f);specPos=ImVec2(screen.x-155*space.scale,screen.y*.435f);positioned=true;}
 if(!liveMode&&options.automatic){clockTime+=ImGui::GetIO().DeltaTime;if(clockTime>=5){clockTime=0;options.stage=(options.stage+1)%4;}}
 if(mask&1)Watermark(interactive);if(mask&2){if(liveMode)LiveHotkeys(interactive);else Hotkeys(interactive);}if(mask&4){if(liveMode)LiveSpectators(interactive);else Spectators(interactive);}if(liveMode&&(mask&8))LiveTimers(interactive);if(!liveMode&&options.indicators)Indicators();
}
}
