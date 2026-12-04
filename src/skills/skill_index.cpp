#include "skills/skill_index.h"
#include "util/min_heap.h"
#include "util/text.h"

#include <string>
#include <unordered_map>
#include <utility>

void SkillIndex::add(std::size_t doc_id, std::string_view text) {
    const std::vector<std::string> words = unique_tokens(text);

    for (const std::string& word : words) {
        postings_[word].push_back(doc_id);
    }
}

const std::vector<std::size_t>* SkillIndex::postings(std::string_view word) const {
    auto found_posting_list = postings_.find(std::string(word));

    if (found_posting_list == postings_.end()) {
        return nullptr;
    }

    return &found_posting_list->second;
}

std::size_t SkillIndex::word_count() const noexcept { return postings_.size(); }

std::vector<std::size_t> SkillIndex::search(std::string_view query, std::size_t k) const {
    if (k == 0) {
        return {};
    }

    const std::vector<std::string> words = unique_tokens(query);
    if (words.empty()) {
        return {};
    }

    std::unordered_map<std::size_t, std::size_t> scores;

    for (const std::string& word : words) {
        auto found_posting_list = postings_.find(word);

        if (found_posting_list == postings_.end()) {
            continue;
        }

        for (std::size_t document_id : found_posting_list->second) {
            ++scores[document_id];
        }
    }

    if (scores.empty()) {
        return {};
    }

    using SearchResult = std::pair<std::size_t, std::size_t>;
    std::vector<SearchResult> possible_results;
    possible_results.reserve(scores.size());

    for (const auto& score_entry : scores) {
        const std::size_t document_id = score_entry.first;
        const std::size_t score = score_entry.second;
        possible_results.push_back({score, document_id});
    }

    auto is_lower_ranked = [](const SearchResult& first_result,
                              const SearchResult& second_result) {
        const std::size_t first_score = first_result.first;
        const std::size_t second_score = second_result.first;

        if (first_score != second_score) {
            return first_score < second_score;
        }

        const std::size_t first_document_id = first_result.second;
        const std::size_t second_document_id = second_result.second;
        return first_document_id > second_document_id;
    };

    std::vector<SearchResult> best_results =
        top_k(possible_results, k, is_lower_ranked);

    std::vector<std::size_t> result;
    result.reserve(best_results.size());

    for (const SearchResult& search_result : best_results) {
        result.push_back(search_result.second);
    }

    return result;
}
