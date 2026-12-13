#pragma once
#include "Api.h"
#include "imgui.h"
#include <mutex>
namespace runtime {
extern std::recursive_mutex mutex;
extern ImGuiContext* context;
void StartHooks();
}
