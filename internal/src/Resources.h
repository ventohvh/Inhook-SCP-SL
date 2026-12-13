#pragma once
#include <windows.h>
#include "imgui.h"
#include <d3d11.h>
#include <vector>
namespace resources {
struct Blob { const void* data=nullptr; unsigned size=0; };
extern ImFont *body, *heading, *logo, *icons, *smallLogo, *indicator;
extern ImFont* brands;
ImFont* OriginalFont(unsigned slot);
extern ID3D11ShaderResourceView* avatar;
bool LoadAvatar(ID3D11Device*);
void ReleaseAvatar();
void SetModule(HMODULE value);
Blob Get(int id);
bool LoadFonts();
struct ItemImage {ID3D11ShaderResourceView* texture=nullptr;unsigned width=0,height=0;};
const ItemImage* ItemIcon(int id);
void LoadItemIcons(ID3D11Device*);
void QueueItemIcon(int id,unsigned width,unsigned height,std::vector<unsigned char> rgba);
void FlushItemIcons(ID3D11Device*);
void ReleaseItemIcons();
std::size_t ItemIconCount();
}
