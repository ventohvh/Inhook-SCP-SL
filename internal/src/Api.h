#pragma once
#include <windows.h>
#include <dxgi.h>
#ifdef SOUFIW_BUILD_DLL
#define SOUFIW_API extern "C" __declspec(dllexport)
#else
#define SOUFIW_API extern "C"
#endif
SOUFIW_API BOOL WINAPI Soufiw_Initialize(IDXGISwapChain* chain);
SOUFIW_API void WINAPI Soufiw_Render(IDXGISwapChain* chain);
SOUFIW_API void WINAPI Soufiw_BeforeResize();
SOUFIW_API void WINAPI Soufiw_Shutdown();
SOUFIW_API void WINAPI Soufiw_SetMenuVisible(BOOL visible);
SOUFIW_API BOOL WINAPI Soufiw_IsMenuVisible();
SOUFIW_API void WINAPI Soufiw_SetWatermarkVisible(BOOL visible);
SOUFIW_API BOOL WINAPI Soufiw_IsWatermarkVisible();
SOUFIW_API void WINAPI Soufiw_SetOverlayMask(unsigned mask); // 1 watermark, 2 hotkeys, 4 spectators, 256 Lua indicators
SOUFIW_API unsigned WINAPI Soufiw_GetOverlayMask();
SOUFIW_API void WINAPI Soufiw_SetDemoStage(int stage); // 0 active, 1 switch, 2 empty, 3 full, -1 auto
SOUFIW_API void WINAPI Soufiw_SelectPage(int page);
SOUFIW_API void WINAPI Soufiw_SelectTheme(int theme);
SOUFIW_API void WINAPI Soufiw_OpenPanel(int panel); // 0 settings, 1 about, 2 local chat, 3 search, 4 weapon groups
SOUFIW_API void WINAPI Soufiw_SetScaleChoices(int menu,int overlay); // 0 Auto, 1 75%, 2 100%, ... 6 200%
SOUFIW_API int WINAPI Soufiw_GetHookStatus(); // 0 waiting, 1 ready, -1 failure
SOUFIW_API int WINAPI Soufiw_RunSelfTests(const wchar_t* report);
