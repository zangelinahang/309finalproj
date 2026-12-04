#include "skills/dep_graph.h"

#include <algorithm>
#include <queue>
#include <functional>
#include <unordered_set>

bool DepGraph::add_node(const std::string& name) {
    if (requires_.find(name) != requires_.end()) {
        return false;
    }

    requires_.emplace(name, std::vector<std::string>{});
    return true;
}

bool DepGraph::add_edge(const std::string& from, const std::string& to) {
    auto starting_node = requires_.find(from);

    if (starting_node == requires_.end()) {
        return false;
    }

    for (const std::string& existing_requirement : starting_node->second) {
        if (existing_requirement == to) {
            return false;
        }
    }

    starting_node->second.push_back(to);
    required_by_[to].push_back(from);
    return true;
}

bool DepGraph::has_node(const std::string& name) const {
    return requires_.find(name) != requires_.end();
}

std::size_t DepGraph::node_count() const noexcept { return requires_.size(); }

const std::vector<std::string>& DepGraph::requirements(const std::string& name) const {
    static const std::vector<std::string> empty;
    auto found_node = requires_.find(name);

    if (found_node == requires_.end()) {
        return empty;
    }

    return found_node->second;
}

bool DepGraph::order_from(const std::string& root, std::vector<std::string>* out,
                          std::string* error) const {
    if (!has_node(root)) {
        if (error) *error = "unknown: " + root;
        return false;
    }

    enum Color { White = 0, Gray = 1, Black = 2 };
    std::unordered_map<std::string, int> visit_status;
    std::vector<std::string> current_path;
    std::vector<std::string> loading_order;

    std::function<bool(const std::string&)> visit_dependencies;
    visit_dependencies = [&](const std::string& node_name) -> bool {
        visit_status[node_name] = Gray;
        current_path.push_back(node_name);

        auto found_node = requires_.find(node_name);

        for (const std::string& requirement_name : found_node->second) {
            auto found_requirement = requires_.find(requirement_name);

            if (found_requirement == requires_.end()) {
                if (error != nullptr) {
                    *error = "missing: " + requirement_name +
                             " (required by " + node_name + ")";
                }
                return false;
            }

            const int requirement_status = visit_status[requirement_name];

            if (requirement_status == Gray) {
                if (error != nullptr) {
                    std::string message = "cycle: ";
                    auto cycle_start = std::find(
                        current_path.begin(), current_path.end(), requirement_name);
                    bool is_first_name = true;

                    for (auto path_position = cycle_start;
                         path_position != current_path.end();
                         ++path_position) {
                        if (!is_first_name) {
                            message += " -> ";
                        }

                        message += *path_position;
                        is_first_name = false;
                    }

                    message += " -> " + requirement_name;
                    *error = std::move(message);
                }

                return false;
            }

            if (requirement_status == White) {
                if (!visit_dependencies(requirement_name)) {
                    return false;
                }
            }
        }

        current_path.pop_back();
        visit_status[node_name] = Black;
        loading_order.push_back(node_name);
        return true;
    };

    if (!visit_dependencies(root)) {
        return false;
    }

    if (out != nullptr) {
        *out = std::move(loading_order);
    }

    return true;
}

std::vector<std::string> DepGraph::dependents(const std::string& name) const {
    struct NameAndDistance {
        std::string name;
        std::size_t distance;
    };

    std::queue<NameAndDistance> names_to_check;
    std::unordered_set<std::string> names_already_checked;
    std::vector<NameAndDistance> found_dependents;

    names_already_checked.insert(name);
    names_to_check.push({name, 0});

    while (!names_to_check.empty()) {
        NameAndDistance current_name = names_to_check.front();
        names_to_check.pop();

        auto found_reverse_entry = required_by_.find(current_name.name);
        if (found_reverse_entry == required_by_.end()) {
            continue;
        }

        std::vector<std::string> next_names = found_reverse_entry->second;
        std::sort(next_names.begin(), next_names.end());

        for (const std::string& dependent_name : next_names) {
            bool was_new_name = names_already_checked.insert(dependent_name).second;

            if (was_new_name) {
                NameAndDistance found_item{
                    dependent_name,
                    current_name.distance + 1
                };

                found_dependents.push_back(found_item);
                names_to_check.push(found_item);
            }
        }
    }

    std::sort(
        found_dependents.begin(),
        found_dependents.end(),
        [](const NameAndDistance& first_item,
           const NameAndDistance& second_item) {
            if (first_item.distance != second_item.distance) {
                return first_item.distance < second_item.distance;
            }

            return first_item.name < second_item.name;
        });

    std::vector<std::string> result;
    result.reserve(found_dependents.size());

    for (const NameAndDistance& found_item : found_dependents) {
        result.push_back(found_item.name);
    }

    return result;
}
