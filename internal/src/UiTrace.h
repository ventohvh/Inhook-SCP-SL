#pragma once
#include "imgui.h"
#include <string>
#include <vector>
namespace ui_trace {
struct Item {
    std::string label, group, type;
    ImVec2 min, max;
    bool* boolean = nullptr;
    int* integer = nullptr;
    unsigned* mask = nullptr;
};
extern std::vector<Item> items;
extern std::string group;
void Add(const char* label, const char* type, ImVec2 min, ImVec2 max, bool* boolean = nullptr, int* integer = nullptr);
}
