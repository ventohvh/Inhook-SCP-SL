#include "UiTrace.h"
std::vector<ui_trace::Item> ui_trace::items;
std::string ui_trace::group;
void ui_trace::Add(const char* label, const char* type, ImVec2 min, ImVec2 max, bool* b, int* i) {
    items.push_back({label, group, type, min, max, b, i});
}
