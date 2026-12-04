#include "memory/memory_index.h"

#include <utility>


MemoryIndex::~MemoryIndex() { clear(); }

bool MemoryIndex::insert(MemoryRecord rec) {
    if (root_ == nullptr) {
        root_ = new Node{std::move(rec), nullptr, nullptr};
        ++count_;
        return true;
    }

    Node* current_node = root_;
    Node* parent_node = nullptr;

    while (current_node != nullptr) {
        parent_node = current_node;

        if (rec.id < current_node->rec.id) {
            current_node = current_node->left;
        } else if (rec.id > current_node->rec.id) {
            current_node = current_node->right;
        } else {
            return false;
        }
    }

    Node* new_node = new Node{std::move(rec), nullptr, nullptr};

    if (new_node->rec.id < parent_node->rec.id) {
        parent_node->left = new_node;
    } else {
        parent_node->right = new_node;
    }

    ++count_;
    return true;
}

const MemoryRecord* MemoryIndex::find(std::uint64_t id) const {
    const Node* current_node = root_;

    while (current_node != nullptr) {
        if (id < current_node->rec.id) {
            current_node = current_node->left;
        } else if (id > current_node->rec.id) {
            current_node = current_node->right;
        } else {
            return &current_node->rec;
        }
    }

    return nullptr;
}

bool MemoryIndex::remove(std::uint64_t id) {
    Node* parent_node = nullptr;
    Node* node_to_remove = root_;

    while (node_to_remove != nullptr && node_to_remove->rec.id != id) {
        parent_node = node_to_remove;

        if (id < node_to_remove->rec.id) {
            node_to_remove = node_to_remove->left;
        } else {
            node_to_remove = node_to_remove->right;
        }
    }

    if (node_to_remove == nullptr) {
        return false;
    }

    if (node_to_remove->left != nullptr && node_to_remove->right != nullptr) {
        Node* replacement_parent = node_to_remove;
        Node* replacement_node = node_to_remove->right;

        while (replacement_node->left != nullptr) {
            replacement_parent = replacement_node;
            replacement_node = replacement_node->left;
        }

        node_to_remove->rec = std::move(replacement_node->rec);

        if (replacement_parent->left == replacement_node) {
            replacement_parent->left = replacement_node->right;
        } else {
            replacement_parent->right = replacement_node->right;
        }

        delete replacement_node;
    } else {
        Node* child_node = nullptr;

        if (node_to_remove->left != nullptr) {
            child_node = node_to_remove->left;
        } else {
            child_node = node_to_remove->right;
        }

        if (parent_node == nullptr) {
            root_ = child_node;
        } else if (parent_node->left == node_to_remove) {
            parent_node->left = child_node;
        } else {
            parent_node->right = child_node;
        }

        delete node_to_remove;
    }

    --count_;
    return true;
}

std::size_t MemoryIndex::size() const noexcept { return count_; }

std::size_t MemoryIndex::height() const {
    return height_of(root_);
}

std::size_t MemoryIndex::height_of(const Node* node) {
    if (node == nullptr) {
        return 0;
    }

    const std::size_t left_height = height_of(node->left);
    const std::size_t right_height = height_of(node->right);

    if (left_height > right_height) {
        return left_height + 1;
    } else {
        return right_height + 1;
    }
}

void MemoryIndex::visit_in_order(
    const Node* node,
    const std::function<void(const MemoryRecord&)>& visit_record) {
    if (node == nullptr) {
        return;
    }

    visit_in_order(node->left, visit_record);
    visit_record(node->rec);
    visit_in_order(node->right, visit_record);
}

void MemoryIndex::delete_tree(Node* node) {
    if (node == nullptr) {
        return;
    }

    delete_tree(node->left);
    delete_tree(node->right);
    delete node;
}

void MemoryIndex::for_each_in_order(const std::function<void(const MemoryRecord&)>& fn) const {
    visit_in_order(root_, fn);
}

void MemoryIndex::clear() {
    if (root_ != nullptr) {
        delete_tree(root_);
        root_ = nullptr;
        count_ = 0;
    } else {
        count_ = 0;
    }
}
