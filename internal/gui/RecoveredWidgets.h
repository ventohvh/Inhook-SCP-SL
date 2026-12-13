#pragma once
#include <cstddef>

namespace recovered_widgets {
// Read a native Combo by its original node id (guest address - 0x10000000).
// Reading an uninitialised control should seed the recovered default first.
using ChoiceReader = int (*)(unsigned originalId, void* user);
bool IsVisible(unsigned originalId, ChoiceReader reader, void* user = nullptr);
std::size_t PredicateCount();
std::size_t DynamicPredicateCount();
}
