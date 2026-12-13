#pragma once
#include "imgui.h"
#include <string>
#include <vector>
namespace demo_overlays {
struct Options {
 bool items[6]={true,false,true,true,false,true};
 bool build=true,twelveHour=false,watermarkTransparent=false;
 int anchor=4,hotkeyStyle=0;
 bool rightAligned=false,dynamicHeader=false,hotkeysTransparent=false;
 bool showEnemies=true,showTeammates=true,spectatorsTransparent=false;
 bool indicators=true,automatic=true;
 int stage=0;
};
struct Snapshot {
 ImVec2 watermarkPos{},watermarkSize{},hotkeysPos{},hotkeysSize{},spectatorsPos{},spectatorsSize{};
 int hotkeyRows=0,spectatorRows=0,indicatorRows=0,watermarkItems=0;
 float hotkeyAlpha[4]{},spectatorAlpha[3]{};
};
struct Hotkey {std::string label,value;bool active=false;};
struct Spectator {unsigned id=0;std::string name,target;};
struct LiveFrame {std::string nickname="SCP: SL",config="Global";bool waiting=true;std::vector<Hotkey> hotkeys;std::vector<Spectator> spectators;std::vector<std::string> timers;};
void SetLiveFrame(LiveFrame frame);
Options& Settings();
struct Layout {ImVec2 hotkeys,spectators,watermark;bool positioned=false;};
Layout GetLayout();
void SetLayout(const Layout& value);
const Snapshot& Inspect();
void Reset();
void SetStage(int stage); // -1 resumes the synthetic timeline
void NextStage();
void Render(bool menuVisible,unsigned nativeMask);
}
