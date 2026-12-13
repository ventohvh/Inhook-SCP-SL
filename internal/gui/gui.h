#pragma once
#include <cstddef>
#include "imgui.h"
#include "../src/GameOverlay.h"
namespace gui {
scp::Options EspOptions();
const char* ActiveConfigName();
void Render(bool interactive=true);
bool UpdateTransitions(bool visible);
float MenuOpacity();
float MenuScale();
float OverlayScale();
void SetScaleChoices(int menu,int overlay);
void LoadPersistentState();
void PersistState(bool visible,bool force=false);
void ResetPersistenceBaseline();
void RenderWatermark(bool menuVisible);
unsigned OverlayMask();
void SetOverlayMask(unsigned mask);
ImU32 PaletteColor(int index);
void SetWatermarkVisible(bool value);
bool IsWatermarkVisible();
const char* WatermarkDemoText();
int CurrentTab();
void SelectTab(int tab);
void SelectTheme(int theme);
void OpenPanel(int panel);
float AnimationValue(unsigned originalId);
float AnimationSpeed();
int ProfileSelection();
int ScriptCount();
int LoadedScriptCount();
int ConfigCount();
int ChatLineCount();
int SettingsSelection();
void SetSearchText(const char* value);
void Reset();
std::size_t StringCount();
std::size_t RecoveredNodeCount();
int WeaponGroupCount();
}
