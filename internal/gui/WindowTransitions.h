#pragma once
#include "imgui.h"
namespace window_transitions {
void Update(); // after menu submission, before overlays
void AppendClosing(ImDrawData* data);
void Clear();
float Opacity(ImGuiID popup);
int ClosingCount();
}
