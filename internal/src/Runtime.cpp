#include "Runtime.h"
#include "PresentGuard.h"
#include "GameOverlay.h"
#include "Resources.h"
#include "RecoveredBlur.h"
#include "../gui/DemoOverlays.h"
#include "../gui/gui.h"
#include "../gui/WindowTransitions.h"
#include "UiTrace.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include "MinHook.h"
#include <d3d11.h>
#include <dxgi1_2.h>
#include <atomic>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
std::recursive_mutex runtime::mutex;
ImGuiContext* runtime::context = nullptr;
namespace {
ComPtr<ID3D11Device> device;
ComPtr<ID3D11DeviceContext> deviceContext;
ComPtr<ID3D11RenderTargetView> target;
IDXGISwapChain* activeChain = nullptr; // non-owning, do not keep the host swap chain alive
HWND window = nullptr;
WNDPROC originalWndProc = nullptr;
std::atomic<bool> visible{true}, stopped{false};
std::atomic<int> hookStatus{0};
std::atomic<bool> shutdownRequested{false};
using PresentFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
using Present1Fn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain1*, UINT, UINT, const DXGI_PRESENT_PARAMETERS*);
using ResizeFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT, UINT);
PresentFn originalPresent = nullptr;
Present1Fn originalPresent1 = nullptr;
ResizeFn originalResize = nullptr;
DWORD presentTls=TLS_OUT_OF_INDEXES; // Remains allocated while pinned callbacks exist.
struct ContextScope {
    ImGuiContext* previous;
    ContextScope() : previous(ImGui::GetCurrentContext()) { ImGui::SetCurrentContext(runtime::context); }
    ~ContextScope() { ImGui::SetCurrentContext(previous == runtime::context ? runtime::context : previous); }
};
bool CreateTarget(IDXGISwapChain* chain) {
    ComPtr<ID3D11Texture2D> buffer;
    if (FAILED(chain->GetBuffer(0, IID_PPV_ARGS(&buffer)))) return false;
    return SUCCEEDED(device->CreateRenderTargetView(buffer.Get(), nullptr, &target));
}
bool InputMessage(UINT msg) {
    return (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) ||
           (msg >= WM_KEYFIRST && msg <= WM_KEYLAST) || msg == WM_INPUT ||
           msg == WM_INPUT_DEVICE_CHANGE;
}
LRESULT CALLBACK MenuWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    std::lock_guard<std::recursive_mutex> guard(runtime::mutex);
    if (!stopped && runtime::context) {
        ContextScope scope;

        if (msg == WM_KEYDOWN && wp == VK_END) { shutdownRequested=true; return 0; }
        if (msg == WM_KEYDOWN && (wp == VK_INSERT || wp == VK_DELETE)) {
            if (!(lp & (1LL << 30))) visible = !visible.load();
            ImGui::GetIO().MouseDrawCursor = visible&&!scp::Panic();
            return 0;
        }
        if (msg == WM_KEYUP && (wp == VK_INSERT || wp == VK_DELETE)) return 0;
        ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp);
        if(msg==WM_INPUT)scp::HandleRawInput(lp);
        if(scp::FreecamInput()&&InputMessage(msg)){if(msg==WM_INPUT)return DefWindowProcW(hwnd,msg,wp,lp);return 0;}
        if (visible&&!scp::Panic()) {
            if (msg == WM_INPUT) return DefWindowProcW(hwnd, msg, wp, lp);
            if (InputMessage(msg)) return 0;
        }
    }
    return originalWndProc ? CallWindowProcW(originalWndProc, hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}
void Draw(IDXGISwapChain* chain, bool test, float x = -1, float y = -1, int button = -1, bool down = false) {
    if (stopped) return;
    if (shutdownRequested) { Soufiw_Shutdown(); return; }
    if (!runtime::context && !Soufiw_Initialize(chain)) return;
    if (chain != activeChain) return;
    ContextScope scope;
    if (!target && !CreateTarget(chain)) return;
    ImGui_ImplDX11_NewFrame();
    auto& io = ImGui::GetIO();
    if (!test) ImGui_ImplWin32_NewFrame();
    else {
        io.DisplaySize = ImVec2(1280, 900);
        io.DeltaTime = 1.f/60.f;
        io.AddFocusEvent(true);
        if (x >= 0) io.AddMousePosEvent(x, y);
        if (button >= 0) io.AddMouseButtonEvent(button, down);
    }
    io.MouseDrawCursor = visible;
    resources::FlushItemIcons(device.Get());
    ImGui::NewFrame();
    ui_trace::items.clear();
    scp::UpdateControls(gui::EspOptions(),visible,GetForegroundWindow()==window);
    const bool shown=visible&&!scp::Panic();io.MouseDrawCursor=shown;
    if(scp::Panic()){gui::UpdateTransitions(false);window_transitions::Clear();}
    else{if(gui::UpdateTransitions(shown))gui::Render(shown);window_transitions::Update();}

    if(!scp::Panic()&&gui::OverlayMask())recovered_blur::Queue(chain,device.Get(),deviceContext.Get());
    auto overlayStyle=ImGui::GetStyle();
    ImGui::GetStyle().ScaleAllSizes(gui::OverlayScale());
    ImGui::PushFont(resources::body,16*gui::OverlayScale());
    scp::Render(gui::EspOptions(),shown);
    ImGui::PopFont();ImGui::GetStyle()=overlayStyle;
    gui::PersistState(visible);
    ImGui::Render();
    window_transitions::AppendClosing(ImGui::GetDrawData());
    // Preserve every OM slot and the depth target. The backend preserves the remaining D3D11 state.
    ID3D11RenderTargetView* saved[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
    ID3D11DepthStencilView* depth = nullptr;
    deviceContext->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, saved, &depth);
    ID3D11RenderTargetView* current = target.Get();
    deviceContext->OMSetRenderTargets(1, &current, nullptr);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    deviceContext->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, saved, depth);
    for (auto* item : saved) if (item) item->Release();
    if (depth) depth->Release();
}
HRESULT STDMETHODCALLTYPE HookPresent(IDXGISwapChain* chain, UINT interval, UINT flags) {
    runtime::PresentGuard reentry(presentTls);
    const bool outer = reentry.Outer();
    if (outer && !(flags & DXGI_PRESENT_TEST)) {

        { std::lock_guard<std::recursive_mutex> guard(runtime::mutex); Draw(chain, false); }
    }
    HRESULT result = originalPresent(chain, interval, flags);

    return result;
}
HRESULT STDMETHODCALLTYPE HookPresent1(IDXGISwapChain1* chain, UINT interval, UINT flags, const DXGI_PRESENT_PARAMETERS* params) {
    runtime::PresentGuard reentry(presentTls);
    const bool outer = reentry.Outer();
    if (outer) {

        if (!(flags & DXGI_PRESENT_TEST)) { std::lock_guard<std::recursive_mutex> guard(runtime::mutex); Draw(chain, false); }
    }
    HRESULT result = originalPresent1(chain, interval, flags, params);

    return result;
}
HRESULT STDMETHODCALLTYPE HookResize(IDXGISwapChain* chain, UINT count, UINT w, UINT h, DXGI_FORMAT format, UINT flags) {
    std::lock_guard<std::recursive_mutex> guard(runtime::mutex);
    if (chain == activeChain) {recovered_blur::Release();target.Reset();}
    return originalResize(chain, count, w, h, format, flags);
}
}
BOOL WINAPI Soufiw_Initialize(IDXGISwapChain* chain) {
    std::lock_guard<std::recursive_mutex> guard(runtime::mutex);
    if (!chain || stopped) return FALSE;
    if (runtime::context) return chain == activeChain;
    DXGI_SWAP_CHAIN_DESC desc{};
    if (FAILED(chain->GetDesc(&desc)) || !IsWindow(desc.OutputWindow)) return FALSE;
    DWORD pid = 0;
    GetWindowThreadProcessId(desc.OutputWindow, &pid);
    if (pid != GetCurrentProcessId()) return FALSE;
    if (FAILED(chain->GetDevice(IID_PPV_ARGS(&device)))) return FALSE;
    device->GetImmediateContext(&deviceContext);
    if (!CreateTarget(chain)) { deviceContext.Reset(); device.Reset(); return FALSE; }
    ImGuiContext* previous = ImGui::GetCurrentContext();
    IMGUI_CHECKVERSION();
    runtime::context = ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigInputTrickleEventQueue = false;
    io.MouseDrawCursor = visible;
    ImGui::StyleColorsDark();
    if (!resources::LoadFonts() || !ImGui_ImplWin32_Init(desc.OutputWindow)) {
        ImGui::DestroyContext(runtime::context); runtime::context = nullptr;
        ImGui::SetCurrentContext(previous); target.Reset(); deviceContext.Reset(); device.Reset(); return FALSE;
    }
    if (!ImGui_ImplDX11_Init(device.Get(), deviceContext.Get())) {
        ImGui_ImplWin32_Shutdown(); ImGui::DestroyContext(runtime::context); runtime::context = nullptr;
        ImGui::SetCurrentContext(previous); target.Reset(); deviceContext.Reset(); device.Reset(); return FALSE;
    }
    window = desc.OutputWindow;
    SetLastError(0);
    originalWndProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(MenuWndProc)));
    if (!originalWndProc && GetLastError()) {
        ImGui_ImplDX11_Shutdown(); ImGui_ImplWin32_Shutdown(); ImGui::DestroyContext(runtime::context);
        runtime::context = nullptr; window = nullptr; target.Reset(); deviceContext.Reset(); device.Reset();
        ImGui::SetCurrentContext(previous); return FALSE;
    }
    activeChain = chain;
    resources::LoadAvatar(device.Get());resources::LoadItemIcons(device.Get());
    gui::LoadPersistentState();
    gui::SelectTab(0);
    ImGui::SetCurrentContext(previous);
    return TRUE;
}
void WINAPI Soufiw_Render(IDXGISwapChain* chain) {
    std::lock_guard<std::recursive_mutex> guard(runtime::mutex); Draw(chain, false);
}
void WINAPI Soufiw_BeforeResize() {
    std::lock_guard<std::recursive_mutex> guard(runtime::mutex); recovered_blur::Release();target.Reset();
}
void WINAPI Soufiw_SetMenuVisible(BOOL value) { visible = value != FALSE; }
BOOL WINAPI Soufiw_IsMenuVisible() { return visible ? TRUE : FALSE; }
void WINAPI Soufiw_SetWatermarkVisible(BOOL value) { std::lock_guard<std::recursive_mutex> guard(runtime::mutex);gui::SetWatermarkVisible(value!=FALSE); }
BOOL WINAPI Soufiw_IsWatermarkVisible() { std::lock_guard<std::recursive_mutex> guard(runtime::mutex);return gui::IsWatermarkVisible()?TRUE:FALSE; }
void WINAPI Soufiw_SetOverlayMask(unsigned mask){std::lock_guard<std::recursive_mutex> guard(runtime::mutex);gui::SetOverlayMask(mask);demo_overlays::Settings().indicators=(mask&256)!=0;}
unsigned WINAPI Soufiw_GetOverlayMask(){std::lock_guard<std::recursive_mutex> guard(runtime::mutex);return gui::OverlayMask()|(demo_overlays::Settings().indicators?256:0);}
void WINAPI Soufiw_SetDemoStage(int stage){std::lock_guard<std::recursive_mutex> guard(runtime::mutex);demo_overlays::SetStage(stage);}
void WINAPI Soufiw_SelectPage(int page) { std::lock_guard<std::recursive_mutex> guard(runtime::mutex);gui::SelectTab(page); }
void WINAPI Soufiw_SelectTheme(int theme) { std::lock_guard<std::recursive_mutex> guard(runtime::mutex);if(runtime::context){ContextScope scope;gui::SelectTheme(theme);} }
void WINAPI Soufiw_OpenPanel(int panel){std::lock_guard<std::recursive_mutex> guard(runtime::mutex);gui::OpenPanel(panel);}
void WINAPI Soufiw_SetScaleChoices(int menu,int overlay){std::lock_guard<std::recursive_mutex> guard(runtime::mutex);gui::SetScaleChoices(menu,overlay);}
int WINAPI Soufiw_GetHookStatus() { return hookStatus; }
void WINAPI Soufiw_Shutdown() {
    std::lock_guard<std::recursive_mutex> guard(runtime::mutex);
    stopped = true;
    scp::Stop();
    if (window && originalWndProc && reinterpret_cast<WNDPROC>(GetWindowLongPtrW(window, GWLP_WNDPROC)) == MenuWndProc)
        SetWindowLongPtrW(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(originalWndProc));
    if (runtime::context) {
        auto* previous = ImGui::GetCurrentContext();
        ImGui::SetCurrentContext(runtime::context);
        gui::PersistState(false,true);window_transitions::Clear();
        ImGui_ImplDX11_Shutdown(); ImGui_ImplWin32_Shutdown(); ImGui::DestroyContext(runtime::context);
        ImGui::SetCurrentContext(previous == runtime::context ? nullptr : previous);
        runtime::context = nullptr;
    }
    recovered_blur::Release();resources::ReleaseAvatar();resources::ReleaseItemIcons();target.Reset(); deviceContext.Reset(); device.Reset(); activeChain = nullptr;
    // Hooked functions become pass-through. Keep the module pinned to avoid unloading an active callback.
}
void runtime::RenderTestFrame(float x, float y, int button, bool down) {
    std::lock_guard<std::recursive_mutex> guard(mutex);
    if (activeChain) Draw(activeChain, true, x, y, button, down);
}
void runtime::StartHooks() {
    presentTls=TlsAlloc();
    if(presentTls==TLS_OUT_OF_INDEXES){hookStatus=-1;OutputDebugStringW(L"Inhook: TLS allocation failed; hooks disabled\n");return;}
    HMODULE pinned = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
        reinterpret_cast<LPCWSTR>(&StartHooks), &pinned);
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = DefWindowProcW; wc.hInstance = pinned; wc.lpszClassName = L"SoufiwMenuD3DProbe";
    if (!RegisterClassExW(&wc)) { hookStatus = -1; return; }
    HWND dummy = CreateWindowExW(0, wc.lpszClassName, L"", WS_OVERLAPPED, 0,0,64,64, nullptr,nullptr,pinned,nullptr);
    if (!dummy) { UnregisterClassW(wc.lpszClassName,pinned); hookStatus = -1; return; }
    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferCount = 1; desc.BufferDesc.Width = desc.BufferDesc.Height = 64;
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; desc.OutputWindow = dummy;
    desc.SampleDesc.Count = 1; desc.Windowed = TRUE; desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    ComPtr<IDXGISwapChain> chain; ComPtr<ID3D11Device> probeDevice; ComPtr<ID3D11DeviceContext> probeContext;
    HRESULT result = D3D11CreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,
        D3D11_SDK_VERSION,&desc,&chain,&probeDevice,nullptr,&probeContext);
    if (FAILED(result)) result = D3D11CreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,
        D3D11_SDK_VERSION,&desc,&chain,&probeDevice,nullptr,&probeContext);
    if (SUCCEEDED(result) && !stopped) {
        void** table = *reinterpret_cast<void***>(chain.Get());
        MH_STATUS mh = MH_Initialize();
        if (mh == MH_OK || mh == MH_ERROR_ALREADY_INITIALIZED) {
            void* present = table[8]; void* resize = table[13]; void* present1 = nullptr;
            bool ok = MH_CreateHook(present,reinterpret_cast<void*>(&HookPresent),reinterpret_cast<void**>(&originalPresent)) == MH_OK;
            ok = (MH_CreateHook(resize,reinterpret_cast<void*>(&HookResize),reinterpret_cast<void**>(&originalResize)) == MH_OK) && ok;
            ComPtr<IDXGISwapChain1> extended;
            if (SUCCEEDED(chain.As(&extended))) {
                present1 = (*reinterpret_cast<void***>(extended.Get()))[22];
                ok = (MH_CreateHook(present1,reinterpret_cast<void*>(&HookPresent1),reinterpret_cast<void**>(&originalPresent1)) == MH_OK) && ok;
            }
            if (ok) {
                MH_QueueEnableHook(present); MH_QueueEnableHook(resize);
                if (present1) MH_QueueEnableHook(present1);
                ok = MH_ApplyQueued() == MH_OK;
            }
            if (!ok) {
                // Only this module's targets, never MH_ALL_HOOKS.
                MH_RemoveHook(present); MH_RemoveHook(resize); if (present1) MH_RemoveHook(present1);
            }
            hookStatus = ok ? 1 : -1;
        } else hookStatus = -1;
    } else hookStatus = -1;
    probeContext.Reset(); probeDevice.Reset(); chain.Reset();
    DestroyWindow(dummy); UnregisterClassW(wc.lpszClassName,pinned);
    if(hookStatus==1) scp::Start();
    OutputDebugStringW(hookStatus == 1 ? L"Soufiw Menu: D3D11 hooks ready\n" : L"Soufiw Menu: D3D11 hooks failed\n");
}
