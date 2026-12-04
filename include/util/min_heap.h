#pragma once
#include <algorithm>
#include <cstddef>
#include <functional>
#include <stdexcept>
#include <utility>
#include <vector>

template <typename T, typename Less = std::less<T>>
class MinHeap {
public:
    explicit MinHeap(Less less = Less()) : less_(std::move(less)) {}

    void push(T value) {
        data_.push_back(std::move(value));
        sift_up(data_.size() - 1);
    }

    const T& top() const {
        if (data_.empty()) {
            throw std::out_of_range("MinHeap::top on empty heap");
        }
        return data_[0];
    }

    T pop() {
        if (data_.empty()) {
            throw std::out_of_range("MinHeap::pop on empty heap");
        }

        T result = std::move(data_[0]);

        if (data_.size() == 1) {
            data_.pop_back();
            return result;
        }
        data_[0] = std::move(data_.back());
        data_.pop_back();
        sift_down(0);
        return result;
    }

    std::size_t size() const noexcept { return data_.size(); }
    bool empty() const noexcept { return data_.empty(); }
    void clear() noexcept { data_.clear(); }

private:
    void sift_up(std::size_t index) {
        while (index > 0) {
            const std::size_t parent_index = (index - 1) / 2;

            if (!less_(data_[index], data_[parent_index])) {
                break;
            }

            std::swap(data_[index], data_[parent_index]);
            index = parent_index;
        }
    }

    void sift_down(std::size_t index) {
        while (true) {
            const std::size_t left_child_index = 2 * index + 1;
            const std::size_t right_child_index = 2 * index + 2;
            std::size_t smallest_index = index;

            if (left_child_index < data_.size()) {
                if (less_(data_[left_child_index], data_[smallest_index])) {
                    smallest_index = left_child_index;
                }
            }

            if (right_child_index < data_.size()) {
                if (less_(data_[right_child_index], data_[smallest_index])) {
                    smallest_index = right_child_index;
                }
            }

            if (smallest_index == index) {
                break;
            }

            std::swap(data_[index], data_[smallest_index]);
            index = smallest_index;
        }
    }

    std::vector<T> data_;
    Less less_;
};

template <typename T, typename Less = std::less<T>>
std::vector<T> top_k(const std::vector<T>& items, std::size_t k, Less less = Less()) {
    if (k == 0 || items.empty()) {
        return {};
    }

    MinHeap<T, Less> best_items(less);

    for (const T& item : items) {
        if (best_items.size() < k) {
            best_items.push(item);
        } else if (less(best_items.top(), item)) {
            best_items.pop();
            best_items.push(item);
        }
    }

    std::vector<T> result;
    result.reserve(best_items.size());

    while (!best_items.empty()) {
        result.push_back(best_items.pop());
    }

    std::reverse(result.begin(), result.end());
    return result;
}
