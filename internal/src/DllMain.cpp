#include "Runtime.h"
#include "Resources.h"
static DWORD WINAPI InitializeThread(void*) {
    runtime::StartHooks();
    return 0;
}
BOOL WINAPI DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        resources::SetModule(module);
        HANDLE thread = CreateThread(nullptr, 0, InitializeThread, nullptr, 0, nullptr);
        if (thread) CloseHandle(thread);
    }
    // Shutdown belongs outside the loader lock. Hook mode stays resident until process exit.
    return TRUE;
}
