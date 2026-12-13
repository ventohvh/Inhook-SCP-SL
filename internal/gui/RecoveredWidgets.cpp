#include "RecoveredWidgets.h"
#include <algorithm>
#include <iterator>

namespace recovered_widgets {
namespace {
struct Predicate {
    unsigned node, target;
    int operation, value; // 0 equal, 1 not equal, 2 constructor-static result.
};
constexpr Predicate predicates[] = {
#include "RecoveredDependencies.inc"
};
}

bool IsVisible(unsigned originalId, ChoiceReader reader, void* user) {
    const auto* end = std::end(predicates);
    const auto* predicate = std::lower_bound(std::begin(predicates), end, originalId,
        [](const Predicate& a, unsigned id) { return a.node < id; });
    if (predicate == end || predicate->node != originalId) return true;
    if (predicate->operation == 2) return predicate->value != 0;
    if (!reader) return true;
    const int choice = reader(predicate->target, user);
    return predicate->operation == 0 ? choice == predicate->value : choice != predicate->value;
}

std::size_t PredicateCount() { return std::size(predicates); }
std::size_t DynamicPredicateCount() {
    return std::count_if(std::begin(predicates), std::end(predicates),
        [](const Predicate& a) { return a.operation != 2; });
}
}
