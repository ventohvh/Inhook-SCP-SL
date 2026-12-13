#pragma once
#include <d3d11.h>
#include <dxgi.h>
#include "imgui.h"
namespace recovered_blur {
void Queue(IDXGISwapChain*,ID3D11Device*,ID3D11DeviceContext*);
void Rect(ImDrawList*,ImVec2,ImVec2,float rounding,float alpha=1.f);
void Release();
bool Ready();
}
