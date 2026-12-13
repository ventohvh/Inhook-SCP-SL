#include "Runtime.h"
#include "PresentGuard.h"
#include "../gui/RecoveredAnimation.h"
#include <future>
#include "Resources.h"
#include "GameOverlay.h"
#include "UiTrace.h"
#include "../gui/gui.h"
#include "../gui/DemoOverlays.h"
#include "imgui_internal.h"
#include <filesystem>
#include <fstream>
namespace gui { int TestPersistence(std::ostream&); }
namespace scp { int TestSilentAim(std::ostream&); int TestEspPreview(std::ostream&); int TestBinds(std::ostream&); int TestRoster(std::ostream&); int TestUnityCapabilities(std::ostream&); }
namespace {
ui_trace::Item Find(const char* type,const char* label=nullptr) {
 for(auto& item:ui_trace::items)if(item.type==type&&(!label||item.label==label))return item;
 return {};
}
void Click(ui_trace::Item item){
 float x=(item.min.x+item.max.x)*.5f,y=(item.min.y+item.max.y)*.5f;
 runtime::RenderTestFrame(x,y);runtime::RenderTestFrame(x,y,0,true);runtime::RenderTestFrame(x,y,0,false);runtime::RenderTestFrame(x,y);
}
void SelectPlayerView(const char* view){
 Click(Find("tab","Players"));Click(Find("toolbar","Player tools"));runtime::RenderTestFrame();Click(Find("player-view",view));
}
}
int WINAPI Soufiw_RunSelfTests(const wchar_t* path) {
 std::lock_guard<std::recursive_mutex> guard(runtime::mutex);
 if(!runtime::context||!path)return 2;
 auto previous=ImGui::GetCurrentContext();ImGui::SetCurrentContext(runtime::context);
 wchar_t oldDir[32768]{};GetEnvironmentVariableW(L"SOUFIW_MENU_STATE_DIR",oldDir,32768);
 auto dir=std::filesystem::path(path).parent_path()/(L"scp-test-state-"+std::to_wstring(GetCurrentProcessId()));
 std::filesystem::create_directories(dir);SetEnvironmentVariableW(L"SOUFIW_MENU_STATE_DIR",dir.c_str());
 std::ofstream log(path);log<<std::unitbuf;int failed=0;
 auto check=[&](bool ok,const char* name){log<<(ok?"PASS ":"FAIL ")<<name<<'\n';failed+=!ok;};
 int errors=0;auto callback=GImGui->ErrorCallback;auto user=GImGui->ErrorCallbackUserData;
 GImGui->ErrorCallback=[](ImGuiContext*,void* user,const char*){++*static_cast<int*>(user);};GImGui->ErrorCallbackUserData=&errors;
 for(int id=101;id<=104;++id)check(resources::Get(id).size>100000,"recovered embedded font");
 gui::Reset();Soufiw_SetMenuVisible(TRUE);runtime::RenderTestFrame();runtime::RenderTestFrame();
 check(resources::ItemIconCount()>=50&&resources::ItemIcon(34)&&resources::ItemIcon(20),"original game item images decode into GPU textures");
 check(resources::Get(112).size>1000000&&resources::ItemIcon(100),"embedded Chaos mesh and original texture atlas available offline");
 float slow=0,fast=0;for(int i=0;i<30;++i)slow=recovered_animation::Approach(slow,true,16,1.f/30);for(int i=0;i<144;++i)fast=recovered_animation::Approach(fast,true,16,1.f/144);
 check(fabsf(slow-fast)<.001f&&slow>.99f,"GUI easing duration is independent of frame rate");
 check(gui::EspOptions().boxWidth==140,"player boxes default to 140 percent width");
 const char* tabs[]={"Players","World","Aim / Weapon","Main","Configs"};
 for(auto label:tabs)check(!Find("tab",label).type.empty(),(std::string("original sidebar: ")+label).c_str());
 check(Find("toolbar","Chat").type.empty()&&Find("toolbar","Search").type.empty()&&!Find("toolbar","Settings").type.empty(),"only implemented toolbar actions are exposed");
 SelectPlayerView("ESP");
 check(gui::EspOptions().enabled&&gui::EspOptions().skeleton&&gui::EspOptions().maxDistance==200,"ESP defaults reach game renderer");
 auto toggle=Find("toggle","Skeleton");check(toggle.boolean!=nullptr,"real skeleton control rendered");Click(toggle);
 check(!gui::EspOptions().skeleton,"skeleton widget changes game options");
 auto slider=Find("slider","Maximum distance");
 float x=slider.min.x+(slider.max.x-slider.min.x)*.4f,y=(slider.min.y+slider.max.y)*.5f;
 runtime::RenderTestFrame(x,y);runtime::RenderTestFrame(x,y,0,true);runtime::RenderTestFrame(x,y,0,false);
 int distance=gui::EspOptions().maxDistance;check(distance>200,"distance slider reaches game options");
 SelectPlayerView("Keybinds");check(gui::CurrentTab()==3&&!Find("combo","ESP mode").type.empty(),"keybind navigation inside original Players tab");
 auto combo=Find("combo","ESP mode");Click(combo);runtime::RenderTestFrame();
 auto choice=Find("choice","Hold");check(!choice.type.empty(),"bind mode popup");Click(choice);
 check(gui::EspOptions().esp.mode==1,"hold mode reaches runtime");
 if(!GImGui->OpenPopupStack.empty())ImGui::ClosePopupToLevel(0,true);runtime::RenderTestFrame();
 SelectPlayerView("Player list");check(gui::CurrentTab()==3&&!Find("toggle","Spectators window").type.empty(),"player list navigation inside original Players tab");
 check(gui::EspOptions().spectators&&!gui::EspOptions().playerList,"spectator window defaults on and floating roster off");
 Click(Find("toggle","Spectators window"));check(!gui::EspOptions().spectators,"spectators toggle reaches renderer");
 gui::PersistState(false,true);gui::Reset();gui::LoadPersistentState();
 check(!gui::EspOptions().skeleton&&gui::EspOptions().maxDistance==distance&&gui::EspOptions().esp.mode==1,"ESP and bind configuration disk roundtrip");
 gui::SelectTab(6);runtime::RenderTestFrame();gui::SelectTab(8);runtime::RenderTestFrame();
 check(!gui::EspOptions().playerList&&!gui::EspOptions().spectators,"roster window configuration disk roundtrip");
 Click(Find("tab","Aim / Weapon"));
 check(!Find("toggle","pSilent aim").type.empty()&&Find("slider","Smoothing").type.empty(),"pSilent replaces camera aim and removes irrelevant smoothing control");
 Click(Find("toggle","pSilent aim"));check(gui::EspOptions().aim,"pSilent toggle reaches runtime options");
 SelectPlayerView("Chams");check(!Find("toggle","Player chams").type.empty()&&!Find("combo","Material style").type.empty(),"real chams controls are available on Players");
 Click(Find("toggle","Player chams"));check(gui::EspOptions().chamsPlayers,"chams toggle reaches material options");Click(Find("toggle","Player chams"));
 SelectPlayerView("Appearance");check(!Find("toggle","ESP preview").type.empty(),"ESP preview has a persisted visibility control");
 failed+=gui::TestPersistence(log);
 for(int page:{2,3,4,6,8}){gui::SelectTab(page);runtime::RenderTestFrame();}
 gui::SelectTab(6);runtime::RenderTestFrame();
 check(!Find("toggle","Noclip").type.empty()&&!Find("combo","Noclip mode").type.empty(),"native noclip controls are exposed on Main");
 check(!Find("toggle","Bunnyhop").type.empty()&&!Find("combo","Bunnyhop mode").type.empty(),"Bunnyhop and bind mode are available directly on Main");
 check(gui::EspOptions().bhopBind.key==ImGuiKey_Space&&gui::EspOptions().bhopBind.mode==1,"Bunnyhop defaults to holding Space");
 Click(Find("toggle","Bunnyhop"));check(gui::EspOptions().bunnyhop,"Bunnyhop switch reaches gameplay options");Click(Find("toggle","Bunnyhop"));
 DWORD slot=TlsAlloc();check(slot!=TLS_OUT_OF_INDEXES,"dynamic Present TLS allocation");
 if(slot!=TLS_OUT_OF_INDEXES){
  {runtime::PresentGuard outer(slot);check(outer.Outer(),"first Present enters dynamic guard");
   {runtime::PresentGuard inner(slot);check(!inner.Outer(),"nested Present1 skips duplicate rendering");}
   check(TlsGetValue(slot)!=nullptr,"nested guard keeps outer Present active");
   auto other=std::async(std::launch::async,[slot](){runtime::PresentGuard separate(slot);return separate.Outer();});
   check(other.get(),"existing threads use independent dynamic Present slots");}
  check(TlsGetValue(slot)==nullptr,"Present guard releases flag on return");
  try {runtime::PresentGuard guard(slot);throw 7;}catch(int){}
  check(TlsGetValue(slot)==nullptr,"Present guard releases flag during exception unwind");TlsFree(slot);
 }
 {runtime::PresentGuard unavailable(TLS_OUT_OF_INDEXES);check(!unavailable.Outer(),"unavailable TLS skips rendering safely");}
 failed+=scp::TestSilentAim(log);
 failed+=scp::TestEspPreview(log);
 failed+=scp::TestBinds(log);
 failed+=scp::TestRoster(log);
 failed+=scp::TestUnityCapabilities(log);
 auto panels=demo_overlays::Inspect();
 check(panels.watermarkItems>0&&panels.hotkeysSize.x>0,"source watermark Hotkeys and Spectators render live data");
 check(demo_overlays::Settings().anchor==4,"reference watermark defaults to bottom right");
 check(errors==0,"no ImGui assertion errors across game pages");
 GImGui->ErrorCallback=callback;GImGui->ErrorCallbackUserData=user;
 gui::Reset();Soufiw_SetMenuVisible(TRUE);runtime::RenderTestFrame();
 SetEnvironmentVariableW(L"SOUFIW_MENU_STATE_DIR",oldDir[0]?oldDir:nullptr);
 ImGui::SetCurrentContext(previous);log<<"FAILED "<<failed<<'\n';return failed?1:0;
}
