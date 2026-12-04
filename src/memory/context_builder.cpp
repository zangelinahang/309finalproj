#include "memory/context_builder.h"
#include "util/min_heap.h"

#include <utility>
#include <vector>

ContextPlan select_context(const std::vector<ContextItem>& items,
                           std::size_t budget, std::size_t keep_recent) {
    ContextPlan plan;
    const std::size_t item_count = items.size();
    std::vector<bool> keep_item(item_count, true);
    std::vector<bool> protected_item(item_count, false);

    std::size_t total_tokens = 0;
    for (const ContextItem& item : items) {
        total_tokens += item.tokens;
    }

    if (total_tokens <= budget) {
        plan.keep.reserve(item_count);

        for (std::size_t index = 0; index < item_count; ++index) {
            plan.keep.push_back(index);
        }

        plan.total_tokens = total_tokens;
        plan.over_budget = false;
        return plan;
    }

    std::size_t recent_start = 0;
    if (keep_recent < item_count) {
        recent_start = item_count - keep_recent;
    }

    for (std::size_t index = 0; index < item_count; ++index) {
        if (items[index].role == Role::System ||
            items[index].pinned ||
            index >= recent_start) {
            protected_item[index] = true;
        }
    }

    using ItemToDrop = std::pair<int, std::size_t>;
    MinHeap<ItemToDrop> items_that_can_be_dropped;

    for (std::size_t index = 0; index < item_count; ++index) {
        if (!protected_item[index]) {
            items_that_can_be_dropped.push({drop_rank(items[index].role), index});
        }
    }

    while (total_tokens > budget && !items_that_can_be_dropped.empty()) {
        ItemToDrop item_to_drop = items_that_can_be_dropped.pop();
        const std::size_t index_to_drop = item_to_drop.second;

        if (keep_item[index_to_drop]) {
            keep_item[index_to_drop] = false;
            total_tokens -= items[index_to_drop].tokens;
        }
    }

    for (std::size_t index = 0; index < item_count; ++index) {
        if (keep_item[index]) {
            plan.keep.push_back(index);
        }
    }

    plan.total_tokens = total_tokens;
    plan.over_budget = total_tokens > budget;
    return plan;
}
