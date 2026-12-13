#pragma once
#include "Api.h"
#include "imgui.h"
#include <mutex>
namespace runtime {
extern std::recursive_mutex mutex;
extern ImGuiContext* context;
void StartHooks();
void RenderTestFrame(float x = -1, float y = -1, int button = -1, bool down = false);
}
