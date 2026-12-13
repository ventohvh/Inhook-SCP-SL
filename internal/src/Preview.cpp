#include "Api.h"
#include <d3d11.h>
#include <d3d11_1.h>
#include <dxgi1_2.h>
#include <wrl/client.h>
#include <wincodec.h>
#include <shellapi.h>
#include <string>
#include <vector>
#include <fstream>
#include <filesystem>
using Microsoft::WRL::ComPtr;
namespace {
ComPtr<ID3D11Device> device;
ComPtr<ID3D11DeviceContext> context;
ComPtr<IDXGISwapChain> chain;
ComPtr<ID3D11RenderTargetView> target;
decltype(&Soufiw_Initialize) initialize;
decltype(&Soufiw_Render) render;
decltype(&Soufiw_BeforeResize) beforeResize;
decltype(&Soufiw_Shutdown) shutdownMenu;
decltype(&Soufiw_SetMenuVisible) setVisible;
decltype(&Soufiw_IsMenuVisible) isVisible;
decltype(&Soufiw_GetHookStatus) hookStatus;
decltype(&Soufiw_RunSelfTests) selfTest;
decltype(&Soufiw_SelectPage) selectPage;
decltype(&Soufiw_SelectTheme) selectTheme;
decltype(&Soufiw_SetOverlayMask) setOverlays;
decltype(&Soufiw_SetDemoStage) setStage;
decltype(&Soufiw_OpenPanel) openPanel;
decltype(&Soufiw_SetScaleChoices) setScale;
bool hooked=false;
bool scene=false;
unsigned hostInputCount=0;
HRESULT MakeTarget() {
    ComPtr<ID3D11Texture2D> buffer;
    HRESULT hr=chain->GetBuffer(0,IID_PPV_ARGS(&buffer));
    if (FAILED(hr)) return hr;
    return device->CreateRenderTargetView(buffer.Get(),nullptr,&target);
}
HRESULT Resize(UINT width,UINT height) {
    if (!chain || !width || !height) return S_OK;
    context->OMSetRenderTargets(0,nullptr,nullptr);
    target.Reset();
    if (!hooked && beforeResize) beforeResize();
    HRESULT hr=chain->ResizeBuffers(0,width,height,DXGI_FORMAT_UNKNOWN,0);
    if (SUCCEEDED(hr)) hr=MakeTarget();
    return hr;
}
LRESULT CALLBACK WndProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
    if(msg==WM_KEYDOWN && wp==VK_F9) ++hostInputCount;
    if (msg==WM_SIZE && wp!=SIZE_MINIMIZED) { Resize(LOWORD(lp),HIWORD(lp)); return 0; }
    if (msg==WM_DESTROY) { PostQuitMessage(0); return 0; }
    if (msg==WM_SYSCOMMAND && (wp&0xfff0)==SC_KEYMENU) return 0;
    return DefWindowProcW(hwnd,msg,wp,lp);
}
void Frame() {
    ID3D11RenderTargetView* view=target.Get();
    context->OMSetRenderTargets(1,&view,nullptr);
    const float clear[]={.075f,.085f,.105f,1.f};
    context->ClearRenderTargetView(view,clear);
    if(scene){
        ComPtr<ID3D11DeviceContext1> extended;if(SUCCEEDED(context.As(&extended))){
            D3D11_TEXTURE2D_DESC d{};ComPtr<ID3D11Texture2D> b;chain->GetBuffer(0,IID_PPV_ARGS(&b));b->GetDesc(&d);
            for(UINT y=0;y<d.Height;y+=24)for(UINT x=0;x<d.Width;x+=24){
                bool light=((x/24+y/24)&1)!=0;float color[]={light?.14f:.035f,light?.22f:.07f,light?.29f:.11f,1};
                D3D11_RECT r{LONG(x),LONG(y),LONG(x+24),LONG(y+24)};extended->ClearView(view,color,&r,1);
            }
        }
    }
    if (!hooked) render(chain.Get());
}
HRESULT Capture(const wchar_t* path) {
    ComPtr<ID3D11Texture2D> buffer,staging;
    HRESULT hr=chain->GetBuffer(0,IID_PPV_ARGS(&buffer));
    if (FAILED(hr)) return hr;
    D3D11_TEXTURE2D_DESC desc{}; buffer->GetDesc(&desc);
    desc.Usage=D3D11_USAGE_STAGING; desc.BindFlags=0; desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ; desc.MiscFlags=0;
    if (FAILED(hr=device->CreateTexture2D(&desc,nullptr,&staging))) return hr;
    context->CopyResource(staging.Get(),buffer.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(hr=context->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped))) return hr;
    std::vector<BYTE> pixels(desc.Width*desc.Height*4);
    for (UINT y=0;y<desc.Height;++y) {
        auto* src=static_cast<BYTE*>(mapped.pData)+y*mapped.RowPitch;
        auto* dst=pixels.data()+y*desc.Width*4;
        for (UINT x=0;x<desc.Width;++x) { dst[x*4]=src[x*4+2]; dst[x*4+1]=src[x*4+1]; dst[x*4+2]=src[x*4]; dst[x*4+3]=255; }
    }
    context->Unmap(staging.Get(),0);
    ComPtr<IWICImagingFactory> factory; ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder; ComPtr<IWICBitmapFrameEncode> frame;
    if (FAILED(hr=CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)))) return hr;
    if (FAILED(hr=factory->CreateStream(&stream)) || FAILED(hr=stream->InitializeFromFilename(path,GENERIC_WRITE)) ||
        FAILED(hr=factory->CreateEncoder(GUID_ContainerFormatPng,nullptr,&encoder)) ||
        FAILED(hr=encoder->Initialize(stream.Get(),WICBitmapEncoderNoCache)) || FAILED(hr=encoder->CreateNewFrame(&frame,nullptr)) ||
        FAILED(hr=frame->Initialize(nullptr)) || FAILED(hr=frame->SetSize(desc.Width,desc.Height))) return hr;
    WICPixelFormatGUID format=GUID_WICPixelFormat32bppBGRA;
    if (FAILED(hr=frame->SetPixelFormat(&format)) || FAILED(hr=frame->WritePixels(desc.Height,desc.Width*4,static_cast<UINT>(pixels.size()),pixels.data())) ||
        FAILED(hr=frame->Commit())) return hr;
    return encoder->Commit();
}
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR,int) {
    int argc=0; LPWSTR* argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    std::wstring report,capture;
    bool test=false,hideMenu=false;int page=0,theme=0,overlayMask=263,demoStage=-1,panel=-1,menuScale=0,espScale=0;
    for (int i=1;i<argc;++i) {
        std::wstring arg=argv[i];
        if (arg==L"--self-test" && i+1<argc) { test=true; report=argv[++i]; }
        else if (arg==L"--capture" && i+1<argc) capture=argv[++i];
        else if (arg==L"--hook-test" && i+1<argc) { hooked=true; test=true; report=argv[++i]; }
        else if (arg==L"--page" && i+1<argc) page=_wtoi(argv[++i]);
        else if (arg==L"--theme" && i+1<argc) theme=_wtoi(argv[++i]);
        else if (arg==L"--hide-menu") hideMenu=true;
        else if (arg==L"--scene") scene=true;
        else if (arg==L"--panel" && i+1<argc)panel=_wtoi(argv[++i]);
        else if (arg==L"--overlays" && i+1<argc)overlayMask=_wtoi(argv[++i]);
        else if (arg==L"--demo-stage" && i+1<argc)demoStage=_wtoi(argv[++i]);
        else if (arg==L"--menu-scale" && i+1<argc)menuScale=_wtoi(argv[++i]);
        else if (arg==L"--esp-scale" && i+1<argc)espScale=_wtoi(argv[++i]);
    }
    LocalFree(argv); CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    if(test||!capture.empty()){
        auto base=std::filesystem::path(test?report:capture).parent_path();
        auto isolated=base/(L"preview-state-"+std::to_wstring(GetCurrentProcessId()));
        std::filesystem::create_directories(isolated);SetEnvironmentVariableW(L"SOUFIW_MENU_STATE_DIR",isolated.c_str());
    }
    WNDCLASSEXW wc{sizeof(wc)}; wc.lpfnWndProc=WndProc; wc.hInstance=instance;
    wc.lpszClassName=L"SoufiwMenuPreview"; wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    if (!RegisterClassExW(&wc)) return 10;
    RECT rect{0,0,1280,900}; AdjustWindowRect(&rect,WS_OVERLAPPEDWINDOW,FALSE);
    HWND hwnd=CreateWindowExW(0,wc.lpszClassName,L"Soufiw - DX11 Menu Preview",WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,CW_USEDEFAULT,rect.right-rect.left,rect.bottom-rect.top,nullptr,nullptr,instance,nullptr);
    if (!hwnd) return 11;
    DXGI_SWAP_CHAIN_DESC desc{}; desc.BufferCount=2; desc.BufferDesc.Width=1280; desc.BufferDesc.Height=900;
    desc.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM; desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.OutputWindow=hwnd; desc.SampleDesc.Count=1; desc.Windowed=TRUE; desc.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
    HRESULT hr=D3D11CreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,D3D11_SDK_VERSION,
        &desc,&chain,&device,nullptr,&context);
    if (FAILED(hr)) hr=D3D11CreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,
        &desc,&chain,&device,nullptr,&context);
    if (FAILED(hr) || FAILED(MakeTarget())) return 12;
    wchar_t exe[MAX_PATH]{}; GetModuleFileNameW(nullptr,exe,MAX_PATH);
    std::wstring dll=exe; dll.resize(dll.find_last_of(L"\\/")+1); dll+=L"Inhook-Internal.dll";
    SetEnvironmentVariableW(L"SOUFIW_MENU_PREVIEW",hooked ? nullptr : L"1");
    HMODULE module=LoadLibraryW(dll.c_str());
    SetEnvironmentVariableW(L"SOUFIW_MENU_PREVIEW",nullptr);
    if (!module) return 13;
#define LOAD(name,variable) variable=reinterpret_cast<decltype(variable)>(GetProcAddress(module,#name)); if (!variable) return 14
    LOAD(Soufiw_Initialize,initialize); LOAD(Soufiw_Render,render); LOAD(Soufiw_BeforeResize,beforeResize);
    LOAD(Soufiw_Shutdown,shutdownMenu); LOAD(Soufiw_SetMenuVisible,setVisible);
    LOAD(Soufiw_IsMenuVisible,isVisible); LOAD(Soufiw_GetHookStatus,hookStatus); LOAD(Soufiw_RunSelfTests,selfTest);
    LOAD(Soufiw_SelectPage,selectPage);LOAD(Soufiw_SelectTheme,selectTheme);
    LOAD(Soufiw_SetScaleChoices,setScale);
    LOAD(Soufiw_SetOverlayMask,setOverlays);LOAD(Soufiw_SetDemoStage,setStage);LOAD(Soufiw_OpenPanel,openPanel);
#undef LOAD
    if (hooked) {
        ULONGLONG deadline=GetTickCount64()+15000;
        while (!hookStatus() && GetTickCount64()<deadline) Sleep(10);
        if (hookStatus()!=1) return 15;
    } else if (!initialize(chain.Get())) return 16;
    if (!test && capture.empty()) { ShowWindow(hwnd,SW_SHOWNORMAL); UpdateWindow(hwnd); }
    for (int i=0;i<12;++i) { Frame(); chain->Present(0,0); }
    int code=0;
    if (test) {
        code=selfTest(report.c_str());
        bool keyboard=true;
        for(UINT key:{VK_INSERT,VK_DELETE}) {
            setVisible(TRUE); SendMessageW(hwnd,WM_KEYDOWN,key,0); keyboard=keyboard && !isVisible();
            SendMessageW(hwnd,WM_KEYDOWN,key,1LL<<30); keyboard=keyboard && !isVisible();
            SendMessageW(hwnd,WM_KEYUP,key,0);
            SendMessageW(hwnd,WM_KEYDOWN,key,0); keyboard=keyboard && isVisible();
            SendMessageW(hwnd,WM_KEYUP,key,0);
        }
        bool resize=SUCCEEDED(Resize(1200,850)); for (int i=0;i<3;++i) { Frame(); chain->Present(0,0); }
        resize=resize && SUCCEEDED(Resize(1280,900));
        unsigned beforeInput=hostInputCount;
        setVisible(FALSE);SendMessageW(hwnd,WM_KEYDOWN,VK_F9,0);SendMessageW(hwnd,WM_KEYUP,VK_F9,0);
        bool inputRestored=hostInputCount==beforeInput+1;
        setVisible(TRUE);SendMessageW(hwnd,WM_KEYDOWN,VK_F9,0);SendMessageW(hwnd,WM_KEYUP,VK_F9,0);
        inputRestored=inputRestored && hostInputCount==beforeInput+1;
        D3D11_VIEWPORT wanted{3,7,511,349,.2f,.8f};context->RSSetViewports(1,&wanted);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP);
        ComPtr<ID3D11Buffer> hostPsBuffer;D3D11_BUFFER_DESC cbd{};cbd.ByteWidth=16;cbd.Usage=D3D11_USAGE_DEFAULT;cbd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        device->CreateBuffer(&cbd,nullptr,&hostPsBuffer);auto* expectedBuffer=hostPsBuffer.Get();context->PSSetConstantBuffers(0,1,&expectedBuffer);
        ID3D11RenderTargetView* expectedTarget=target.Get();context->OMSetRenderTargets(1,&expectedTarget,nullptr);
        render(chain.Get());
        ID3D11RenderTargetView* actualTarget=nullptr;context->OMGetRenderTargets(1,&actualTarget,nullptr);
        UINT viewportCount=1;D3D11_VIEWPORT actualViewport{};context->RSGetViewports(&viewportCount,&actualViewport);
        D3D11_PRIMITIVE_TOPOLOGY topology{};context->IAGetPrimitiveTopology(&topology);
        bool statePreserved=actualTarget==expectedTarget&&viewportCount==1&&actualViewport.TopLeftX==wanted.TopLeftX&&actualViewport.Width==wanted.Width&&topology==D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP;
        ID3D11Buffer* actualBuffer=nullptr;context->PSGetConstantBuffers(0,1,&actualBuffer);statePreserved=statePreserved&&actualBuffer==expectedBuffer&&expectedBuffer;if(actualBuffer)actualBuffer->Release();
        if(actualTarget)actualTarget->Release();
        bool present1=true;ComPtr<IDXGISwapChain1> extended;
        if(hooked && SUCCEEDED(chain.As(&extended))){DXGI_PRESENT_PARAMETERS params{};Frame();present1=SUCCEEDED(extended->Present1(0,0,&params));}
        std::ofstream log(std::filesystem::path(report),std::ios::app);
        log<<(keyboard?"PASS":"FAIL")<<" INSERT + DELETE visibility toggles and key-repeat suppression\n";
        log<<(resize?"PASS":"FAIL")<<" D3D11 resize and next-frame render\n";
        log<<(inputRestored?"PASS":"FAIL")<<" host keyboard input restored while hidden and captured while visible\n";
        log<<(statePreserved?"PASS":"FAIL")<<" D3D11 render target, viewport, topology and PS constant buffer preserved during internal overlay rendering\n";
        if(hooked)log<<(present1?"PASS":"FAIL")<<" Present1 hook dispatch\n";
        log<<"MODE "<<(hooked?"automatic Present/Resize hooks":"exported DLL rendering")<<"\n";
        if (!keyboard || !resize || !inputRestored || !statePreserved || !present1) code=1;
    }
    if (!capture.empty()) {
        selectPage(page);selectTheme(theme);setScale(menuScale,espScale);setVisible(hideMenu?FALSE:TRUE);setOverlays(overlayMask);setStage(demoStage);if(panel>=0)openPanel(panel);
        for(int i=0;i<36;++i){Frame();if(i<35)chain->Present(0,0);Sleep(16);}
        // Hook mode draws inside Present; ordinary capture renders directly into the backbuffer.
        if (FAILED(Capture(capture.c_str()))) code=17;
    }
    if (!test && capture.empty()) {
        bool done=false;
        while (!done) {
            MSG msg{};
            while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); if (msg.message==WM_QUIT) done=true; }
            if (done) break;
            Frame(); chain->Present(1,0);
        }
    }
    shutdownMenu();
    if(test){unsigned n=hostInputCount;SendMessageW(hwnd,WM_KEYDOWN,VK_F9,0);SendMessageW(hwnd,WM_KEYUP,VK_F9,0);bool restored=hostInputCount==n+1;std::ofstream log(std::filesystem::path(report),std::ios::app);log<<(restored?"PASS":"FAIL")<<" original WndProc restored after shutdown\n";if(!restored)code=1;}
    context->ClearState(); target.Reset(); chain.Reset(); context.Reset(); device.Reset();
    if (!hooked) FreeLibrary(module);
    if (IsWindow(hwnd)) DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName,instance); CoUninitialize();
    return code;
}
