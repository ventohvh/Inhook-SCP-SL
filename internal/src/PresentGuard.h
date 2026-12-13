#pragma once
#include <windows.h>

namespace runtime {
// Allocated explicitly before enabling hooks; does not depend on PE static TLS.
class PresentGuard {
    DWORD slot;
    bool entered=false;
public:
    explicit PresentGuard(DWORD index):slot(index) {
        DWORD error=GetLastError();
        if(slot!=TLS_OUT_OF_INDEXES&&!TlsGetValue(slot))
            entered=TlsSetValue(slot,reinterpret_cast<void*>(1))!=FALSE;
        SetLastError(error);
    }
    ~PresentGuard(){
        DWORD error=GetLastError();
        if(entered)TlsSetValue(slot,nullptr);
        SetLastError(error);
    }
    bool Outer() const { return entered; }
    PresentGuard(const PresentGuard&)=delete;
    PresentGuard& operator=(const PresentGuard&)=delete;
};
}
