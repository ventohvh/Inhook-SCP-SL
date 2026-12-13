#pragma once
#include "imgui.h"
#include <string>
#include <windows.h>
namespace scp {
struct Bind { int key=0, mode=0; }; // Always, Hold, Toggle, Inverse hold
struct Options {
    bool enabled=true, boxes=true, names=true, roles=true, distance=true, skeleton=true;
    bool hotkeys=true, watermark=true, roleColors=true;
    bool playerList=false, spectators=true;
    int maxDistance=200, thickness=1;
    float color[4]={0,.68f,.91f,1};
    Bind esp, bones;
    bool health=true,healthBar=true;
    bool items=false,keycards=true,weapons=true,medical=true,scpItems=true,grenades=true,otherItems=false;
    int itemDistance=100;unsigned cardPermissions=0;bool cardRequireAll=false;
    bool navigation=false,navRooms=true,navExits=true,navLifts=true,navGenerators=true,navIntercom=true;
    int navDistance=300;
    bool ammo=true,armor=true,categoryDistances=true,compatibleAmmo=false;
    int itemRanges[8]={100,80,60,60,100,60,60,40};
    int lootMode=1;unsigned usefulCategories=13;
    bool nav914=true,navMicro=true,navCheckpoints=true,navDistanceText=true;
    bool declutter=true,labelBackground=true,fadeLabels=true,hideDistantNames=false;
    int textSize=14,maxLabels=80,boxStyle=0,boxWidth=140;float nameDistance=80;
    ImU32 roleTints[6]={IM_COL32(255,101,122,255),IM_COL32(101,201,255,255),IM_COL32(118,219,133,255),IM_COL32(255,181,107,255),IM_COL32(255,237,145,255),IM_COL32(217,226,240,255)};
    bool fullbright=false,noFog=false,noPostFX=false,noFlash=false;
    bool aim=false,aimVisibility=true,aimEnemies=true,aimFovCircle=true,aimTargetLine=false;
    int aimFov=10,aimBone=0,aimDistance=150;
    bool trigger=false;int triggerDelay=120;
    bool recoil=false;int recoilScale=30;
    bool bunnyhop=false,freecam=false;int freecamSpeed=8;
    bool timers=false;
    bool thirdPerson=false,customModel=false,cameraCollision=true;int cameraDistance=250,cameraHeight=15,modelScale=100;
    Bind thirdPersonBind{ImGuiKey_F5,2};
    Bind aimBind{ImGuiKey_MouseRight,1},triggerBind{ImGuiKey_MouseX1,1},freecamBind{ImGuiKey_F6,2},bhopBind{ImGuiKey_Space,1};
    bool chamsPlayers=false,chamsWeapon=false,chamsLoot=false,chamsHidden=false,chamsEnemies=false,chamsRainbow=false,chamsPulse=false;
    int chamsStyle=0,chamsOpacity=100,chamsMetallic=80,chamsSmoothness=70,chamsGlow=2,chamsSpeed=20,chamsSaturation=100,chamsBrightness=100,chamsDistance=150;
    float chamsColors[4][4]={{.15f,.7f,1,1},{1,.25f,.2f,1},{.8f,.3f,1,1},{1,.75f,.15f,1}};
    bool itemIcons=true,itemNames=true,itemDistanceText=true,espPreview=true;int itemIconSize=24;
    int nameAnchor=0,infoAnchor=1,healthSide=0,previewYaw=25;
    bool noclip=false;Bind noclipBind{ImGuiKey_F7,2};
    int panicKey=ImGuiKey_Pause;
};
void Start();
void UpdateControls(const Options&,bool menuVisible,bool foreground);
bool Panic();
bool FreecamInput();
void HandleRawInput(LPARAM data);
void Stop();
void Render(const Options&, bool menuVisible);
void RenderPlayerList(float tableHeight=240);
const char* Status();
const char* AimStatus();
const char* CameraStatus();
const char* NoclipStatus();
const char* ChamsStatus();
void DrawEspPreview(ImDrawList*,ImVec2,ImVec2,const Options&,float yaw);
std::string DataStatus();
}
