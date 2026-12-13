#include "Resources.h"
#include "../gui/OriginalMetrics.h"
#include <string>
#include <map>
#include <mutex>
#include <wrl/client.h>
#include <wincodec.h>
namespace resources {
static HMODULE module=nullptr;
ImFont *body=nullptr,*heading=nullptr,*logo=nullptr,*icons=nullptr,*smallLogo=nullptr,*indicator=nullptr;
ImFont* brands=nullptr;
static ImFont* originalFonts[25]{};
ImFont* OriginalFont(unsigned slot){return slot<25?originalFonts[slot]:body;}
ID3D11ShaderResourceView* avatar=nullptr;
void ReleaseAvatar(){if(avatar){avatar->Release();avatar=nullptr;}}
bool LoadAvatar(ID3D11Device* device){
    static const unsigned char rgba[]={
#include "../assets/Avatar.inc"
    };
    ReleaseAvatar();D3D11_TEXTURE2D_DESC d{};d.Width=66;d.Height=78;d.MipLevels=d.ArraySize=1;d.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    d.SampleDesc.Count=1;d.Usage=D3D11_USAGE_IMMUTABLE;d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA data{rgba,66*4,0};ID3D11Texture2D* tex=nullptr;
    if(FAILED(device->CreateTexture2D(&d,&data,&tex)))return false;
    HRESULT hr=device->CreateShaderResourceView(tex,nullptr,&avatar);tex->Release();return SUCCEEDED(hr);
}
void SetModule(HMODULE value) { module=value; }
Blob Get(int id) {
    HRSRC item=FindResourceW(module,MAKEINTRESOURCEW(id),RT_RCDATA);
    if (!item) return {};
    HGLOBAL loaded=LoadResource(module,item);
    return {loaded?LockResource(loaded):nullptr,SizeofResource(module,item)};
}
bool LoadFonts() {
    auto& io=ImGui::GetIO();
    static const ImWchar textRange[]={0x20,0x024f,0x0400,0x052f,0xe000,0xf8ff,0};
    static const ImWchar iconRange[]={0xe000,0xf8ff,0};
    ImFontConfig cfg; cfg.FontDataOwnedByAtlas=false; cfg.OversampleH=3;cfg.OversampleV=1;
    auto add=[&](int id,float size,const ImWchar* ranges) {
        Blob blob=Get(id);
        return blob.data?io.Fonts->AddFontFromMemoryTTF(const_cast<void*>(blob.data),static_cast<int>(blob.size),size,&cfg,ranges):nullptr;
    };
    const struct{int id;float size;} fontSlots[]={
#include "../gui/RecoveredFonts.inc"
    };
    for(unsigned i=0;i<25;++i){
        originalFonts[i]=add(fontSlots[i].id,fontSlots[i].size,textRange);
        // Original_IconFont_Init 0x41C4A9A0/0x41C4A9C4 merges Pro then Brands.
        ImFontConfig merged=cfg;merged.MergeMode=true;merged.DstFont=originalFonts[i];
        for(int id:{104,110}){Blob b=Get(id);if(b.data)io.Fonts->AddFontFromMemoryTTF(const_cast<void*>(b.data),int(b.size),fontSlots[i].size,&merged,iconRange);}
    }
    body=originalFonts[13];heading=originalFonts[11];logo=originalFonts[6];smallLogo=originalFonts[8];
    icons=add(104,16.f,iconRange);brands=add(110,16.f,iconRange);
    wchar_t fonts[MAX_PATH]{};GetWindowsDirectoryW(fonts,MAX_PATH);
    char fontFile[MAX_PATH]{};WideCharToMultiByte(CP_UTF8,0,fonts,-1,fontFile,MAX_PATH,nullptr,nullptr);
    std::string calibri=std::string(fontFile)+"/Fonts/calibrib.ttf";
    ImFontConfig local;local.OversampleH=local.OversampleV=2;
    indicator=GetFileAttributesA(calibri.c_str())!=INVALID_FILE_ATTRIBUTES?io.Fonts->AddFontFromFileTTF(calibri.c_str(),25,&local,textRange):body;
    io.FontDefault=body;
    auto& style=ImGui::GetStyle(); style.WindowPadding=ImVec2(0,0); style.WindowBorderSize=0;
    style.PopupRounding=original_metrics::PopupRounding; style.PopupBorderSize=1; style.FrameRounding=original_metrics::FrameRounding;
    style.Colors[ImGuiCol_PopupBg]=ImVec4(.025f,.055f,.08f,1);
    style.Colors[ImGuiCol_Border]=ImVec4(.02f,.15f,.21f,1);
    style.Colors[ImGuiCol_FrameBg]=ImVec4(.025f,.075f,.11f,1);
    style.Colors[ImGuiCol_Button]=ImVec4(.025f,.13f,.19f,1);
    style.Colors[ImGuiCol_Header]=ImVec4(.015f,.22f,.31f,1);
    style.Colors[ImGuiCol_CheckMark]=ImVec4(0,.68f,.91f,1);
    style.Colors[ImGuiCol_SliderGrab]=ImVec4(.2f,.5f,.9f,1);
    style.Colors[ImGuiCol_Text]=ImVec4(.68f,.77f,.82f,1);
    for(auto* font:originalFonts)if(!font)return false;
    return body&&heading&&logo&&icons&&smallLogo&&brands;
}
}

namespace resources {
#include "ItemImages.inc"
}
