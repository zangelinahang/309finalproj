// tests/final/test_final.cpp — YOUR TEST SUITE (spec §8).
//
// You need at least 20 tests. The 8 examples below are given and count:
//   Memory  (4): heap, lru, bst, ctx
//   Policy  (2): pol x2
//   Skills  (2): graph, index
// Write at least 12 more of your own, covering the list in spec §8.
// Name tests <area>_<what> with the areas heap, lru, bst, ctx, pol, graph,
// index, so the summary groups them.
//
//   ./build/test_final              run everything
//   ./build/test_final lru_         only tests whose names start with lru_
//   ./build/test_final =lru_evicts_least_recently_used    one test, exactly
//   ./build/test_final --list       list test names
//
// If a sanitizer error (ASan/UBSan) aborts the run, the tests after it do
// not run: rerun the failing test alone with =its_name and read the FIRST
// stack frame that is in your own file.
//
// CHECK_EQ(a, b) prints both values when it fails (vectors too), so prefer
// it over CHECK(a == b).
//
// Helpers you can use (tests/test_helpers.h): TempDir, write_text,
// write_skill, FixedPolicy, ScriptedConfirmer, LinesInput, StringOutput,
// parse_ok, args1. ManualClock is in policy/policy.h.

#include "../mini_test.h"
#include "../test_helpers.h"

#include "memory/context_builder.h"
#include "memory/memory_index.h"
#include "memory/memory_store.h"
#include "policy/policies.h"
#include "policy/policy_chain.h"
#include "skills/dep_graph.h"
#include "skills/skill_catalog.h"
#include "skills/skill_index.h"
#include "util/lru_cache.h"
#include "util/min_heap.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <random>
#include <stdexcept>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// =========================================================================
// Memory — 4 examples
// =========================================================================

// Example 1 (heap): items come back smallest first, duplicates included.
TEST(heap_pops_in_order) {
    MinHeap<int> h;
    for (int x : {5, 1, 4, 1, 3}) h.push(x);
    CHECK_EQ(h.size(), std::size_t{5});
    CHECK_EQ(h.top(), 1);
    std::vector<int> got;
    while (!h.empty()) got.push_back(h.pop());
    CHECK_EQ(got, (std::vector<int>{1, 1, 3, 4, 5}));
}

// Example 2 (lru): the least recently USED entry is evicted, and get()
// counts as a use.
TEST(lru_evicts_least_recently_used) {
    LruCache<std::string, int> c(2);
    c.put("a", 1);
    c.put("b", 2);
    REQUIRE(c.get("a") != nullptr);   // "a" is now the most recent
    c.put("c", 3);                    // full: "b" must go
    CHECK(c.contains("a"));
    CHECK(!c.contains("b"));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"c", "a"}));
    CHECK_EQ(c.stats().evictions, std::size_t{1});
}

// Example 3 (bst): removing a node with two children keeps the tree sorted,
// keeps every other record, and lowers size() by exactly one.
TEST(bst_remove_two_children) {
    MemoryIndex t;
    for (std::uint64_t id : {50, 30, 70, 60, 80}) REQUIRE(t.insert(MemoryRecord{id, "m" + std::to_string(id)}));
    REQUIRE(t.remove(70));
    std::vector<std::uint64_t> ids;
    t.for_each_in_order([&](const MemoryRecord& r) { ids.push_back(r.id); });
    CHECK_EQ(ids, (std::vector<std::uint64_t>{30, 50, 60, 80}));
    CHECK(t.find(70) == nullptr);
    REQUIRE(t.find(80) != nullptr);
    CHECK_EQ(t.find(80)->text, std::string("m80"));
    CHECK_EQ(t.size(), std::size_t{4});
}

// Example 4 (ctx): the worked example in spec §4.4.
TEST(ctx_spec_example) {
    std::vector<ContextItem> items{
        {Role::System, 10, false},     // 0  protected
        {Role::User, 10, false},       // 1
        {Role::Assistant, 10, false},  // 2  dropped 3rd (oldest assistant)
        {Role::Tool, 10, false},       // 3  dropped 1st
        {Role::Assistant, 10, false},  // 4
        {Role::Tool, 10, false},       // 5  dropped 2nd
        {Role::User, 10, false},       // 6  recent: protected
        {Role::Assistant, 10, false}}; // 7  recent: protected
    ContextPlan p = select_context(items, 50, 2);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 1, 4, 6, 7}));
    CHECK_EQ(p.total_tokens, std::size_t{50});
    CHECK(!p.over_budget);
}

// =========================================================================
// Policy — 2 examples
// =========================================================================

// Example 5 (pol): the sliding window. A request exactly `window` seconds
// after an allowed one no longer counts it.
TEST(pol_rate_limit_window_boundary) {
    ManualClock clock(100);
    RateLimitPolicy p(2, 10.0, clock);   // at most 2 per 10 s
    CommandRequest req;
    req.program = "ls";
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 100
    clock.advance(1);
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 101
    clock.advance(1);
    CHECK(p.evaluate(req).kind == Decision::Kind::Deny);    // t = 102: two in the window
    clock.advance(8);
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 110: 100 has left (110 - 100 = 10)
    CHECK(p.tracked() <= 2u);
}

// Example 6 (pol): first Deny wins and later policies are not asked; with no
// Deny, the FIRST Ask is returned unchanged.
TEST(pol_chain_first_deny_stops_first_ask_wins) {
    auto ask1 = std::make_unique<FixedPolicy>(Decision::Kind::Ask, "ask1");
    auto ask2 = std::make_unique<FixedPolicy>(Decision::Kind::Ask, "ask2");
    PolicyChain chain;
    REQUIRE(chain.add(std::make_unique<FixedPolicy>(Decision::Kind::Allow, "ok")));
    REQUIRE(chain.add(std::move(ask1)));
    REQUIRE(chain.add(std::move(ask2)));
    CommandRequest req;
    req.program = "git";
    Decision d = chain.evaluate(req);
    CHECK(d.kind == Decision::Kind::Ask);
    CHECK_EQ(d.policy, std::string("ask1"));

    auto deny = std::make_unique<FixedPolicy>(Decision::Kind::Deny, "no");
    auto after = std::make_unique<FixedPolicy>(Decision::Kind::Allow, "after");
    FixedPolicy* after_ptr = after.get();   // still valid: the chain owns it now
    REQUIRE(chain.add(std::move(deny)));
    REQUIRE(chain.add(std::move(after)));
    d = chain.evaluate(req);
    CHECK(d.kind == Decision::Kind::Deny);
    CHECK_EQ(d.policy, std::string("no"));
    CHECK_EQ(after_ptr->calls, 0);     // never evaluated: the chain stopped at the Deny
}

// =========================================================================
// Skills — 2 examples
// =========================================================================

// Example 7 (graph): post-order load order, and a cycle message that lists
// only the nodes still on the DFS path (b is already finished).
TEST(graph_order_and_cycle_message) {
    DepGraph g;
    for (const char* n : {"a", "b", "c", "d"}) g.add_node(n);
    g.add_edge("a", "b");   // a requires b
    g.add_edge("a", "c");
    g.add_edge("b", "d");
    g.add_edge("c", "d");   // diamond: d is reached twice, but it is not a cycle
    std::vector<std::string> order;
    std::string error;
    REQUIRE(g.order_from("a", &order, &error));
    CHECK_EQ(order, (std::vector<std::string>{"d", "b", "c", "a"}));

    g.add_edge("c", "a");   // now a -> c -> a is a cycle
    CHECK(!g.order_from("a", &order, &error));
    CHECK_EQ(error, std::string("cycle: a -> c -> a"));
}

// Example 8 (index): rank by number of distinct query words; ties go to the
// smaller doc id.
TEST(index_ranking_and_ties) {
    SkillIndex ix;
    ix.add(0, "format numbers");
    ix.add(1, "csv report with table and numbers");
    ix.add(2, "table format");
    ix.add(3, "unrelated");
    CHECK_EQ(ix.search("csv table numbers", 10), (std::vector<std::size_t>{1, 0, 2}));
    CHECK_EQ(ix.search("format table", 1), (std::vector<std::size_t>{2}));
    REQUIRE(ix.postings("numbers") != nullptr);
    CHECK_EQ(*ix.postings("numbers"), (std::vector<std::size_t>{0, 1}));
}


// =========================================================================
// Additional coverage
// =========================================================================

TEST(heap_empty_and_top_k_edges) {
    MinHeap<int> h;
    CHECK_THROWS(h.top(), std::out_of_range);
    CHECK_THROWS(h.pop(), std::out_of_range);
    CHECK_EQ(top_k(std::vector<int>{1, 5, 3}, 0), (std::vector<int>{}));
    CHECK_EQ(top_k(std::vector<int>{1, 5, 3}, 9), (std::vector<int>{5, 3, 1}));
}

TEST(heap_custom_comparator_and_random_agreement) {
    MinHeap<int, std::greater<int>> maxh;
    for (int x : {2, 9, 4, 9, 1}) maxh.push(x);
    CHECK_EQ(maxh.pop(), 9);
    CHECK_EQ(maxh.pop(), 9);

    std::mt19937 rng(309);
    std::vector<int> data(1000);
    for (int& x : data) x = static_cast<int>(rng() % 100000);
    auto got = top_k(data, 25);
    auto expected = data;
    std::sort(expected.begin(), expected.end(), std::greater<int>());
    expected.resize(25);
    CHECK_EQ(got, expected);
}

TEST(lru_update_capacity_and_stats) {
    LruCache<std::string, int> zero(0);
    zero.put("x", 1);
    CHECK_EQ(zero.size(), std::size_t{0});
    CHECK(zero.get("x") == nullptr);
    CHECK_EQ(zero.stats().misses, std::size_t{1});

    LruCache<std::string, int> one(1);
    one.put("a", 1);
    one.put("a", 7);
    REQUIRE(one.get("a") != nullptr);
    CHECK_EQ(*one.get("a"), 7);
    one.put("b", 2);
    CHECK(!one.contains("a"));
    CHECK(one.contains("b"));
    CHECK_EQ(one.stats().evictions, std::size_t{1});
}

TEST(lru_erase_head_middle_tail) {
    LruCache<std::string, int> c(4);
    c.put("a", 1); c.put("b", 2); c.put("c", 3); c.put("d", 4);
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"d", "c", "b", "a"}));
    REQUIRE(c.erase("d"));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"c", "b", "a"}));
    REQUIRE(c.erase("b"));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"c", "a"}));
    REQUIRE(c.erase("a"));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"c"}));
    CHECK(!c.erase("missing"));
}

TEST(bst_insert_find_duplicate_and_remove_cases) {
    MemoryIndex t;
    for (std::uint64_t id : {50, 30, 70, 20, 40, 60, 80}) REQUIRE(t.insert({id, std::to_string(id)}));
    CHECK(!t.insert({50, "duplicate"}));
    CHECK_EQ(t.size(), std::size_t{7});
    REQUIRE(t.find(40) != nullptr);
    CHECK_EQ(t.find(40)->text, std::string("40"));
    REQUIRE(t.remove(20));       // leaf
    REQUIRE(t.remove(30));       // one child (40)
    REQUIRE(t.remove(50));       // root, two children
    CHECK_EQ(t.size(), std::size_t{4});
    std::vector<std::uint64_t> ids;
    t.for_each_in_order([&](const MemoryRecord& r){ ids.push_back(r.id); });
    CHECK_EQ(ids, (std::vector<std::uint64_t>{40, 60, 70, 80}));
}

TEST(bst_height_shapes) {
    MemoryIndex chain;
    for (std::uint64_t id = 1; id <= 20; ++id) REQUIRE(chain.insert({id, "x"}));
    CHECK_EQ(chain.height(), std::size_t{20});

    MemoryIndex shaped;
    for (std::uint64_t id : {4, 2, 6, 1, 3, 5, 7}) REQUIRE(shaped.insert({id, "x"}));
    CHECK_EQ(shaped.height(), std::size_t{3});
}

TEST(ctx_protected_and_over_budget) {
    std::vector<ContextItem> items{
        {Role::System, 30, false},
        {Role::Tool, 20, false},
        {Role::Assistant, 20, true},
        {Role::User, 20, false}
    };
    ContextPlan p = select_context(items, 40, 1);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 2, 3}));
    CHECK_EQ(p.total_tokens, std::size_t{70});
    CHECK(p.over_budget);
}

TEST(ctx_drop_rank_then_oldest) {
    std::vector<ContextItem> items{
        {Role::User, 10, false},
        {Role::Assistant, 10, false},
        {Role::Tool, 10, false},
        {Role::Tool, 10, false},
        {Role::Assistant, 10, false}
    };
    ContextPlan p = select_context(items, 30, 0);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 1, 4}));
}

TEST(pol_individual_policies) {
    CommandRequest ls; ls.program = "ls";
    CommandRequest rm; rm.program = "rm"; rm.args = {"-rf", "/"};
    CommandRequest git; git.program = "git";

    AllowlistPolicy allow({"ls", "git"});
    CHECK(allow.evaluate(ls).kind == Decision::Kind::Allow);
    CHECK(allow.evaluate(rm).kind == Decision::Kind::Deny);

    ArgumentPatternPolicy patterns({";", "rm -rf", ""});
    CHECK(patterns.evaluate(ls).kind == Decision::Kind::Allow);
    CHECK(patterns.evaluate(rm).kind == Decision::Kind::Deny);

    ConfirmPolicy confirm({"git"});
    CHECK(confirm.evaluate(git).kind == Decision::Kind::Ask);
    CHECK(confirm.evaluate(ls).kind == Decision::Kind::Allow);
}

TEST(pol_zero_limit_and_nested_chain) {
    ManualClock clock;
    RateLimitPolicy zero(0, 60.0, clock);
    CommandRequest req; req.program = "ls";
    CHECK(zero.evaluate(req).kind == Decision::Kind::Deny);
    CHECK_EQ(zero.tracked(), std::size_t{0});

    auto inner = std::make_unique<PolicyChain>();
    REQUIRE(inner->add(std::make_unique<FixedPolicy>(Decision::Kind::Deny, "leaf")));
    PolicyChain outer;
    REQUIRE(outer.add(std::move(inner)));
    Decision d = outer.evaluate(req);
    CHECK(d.kind == Decision::Kind::Deny);
    CHECK_EQ(d.policy, std::string("leaf"));
}

TEST(graph_missing_self_loop_and_unknown) {
    DepGraph g;
    REQUIRE(g.add_node("a"));
    REQUIRE(g.add_edge("a", "gone"));
    std::vector<std::string> out;
    std::string error;
    CHECK(!g.order_from("a", &out, &error));
    CHECK_EQ(error, std::string("missing: gone (required by a)"));
    CHECK(!g.order_from("z", &out, &error));
    CHECK_EQ(error, std::string("unknown: z"));

    DepGraph self;
    REQUIRE(self.add_node("a"));
    REQUIRE(self.add_edge("a", "a"));
    CHECK(!self.order_from("a", &out, &error));
    CHECK_EQ(error, std::string("cycle: a -> a"));
}

TEST(graph_dependents_distance_then_name) {
    DepGraph g;
    for (const char* n : {"base", "b", "a", "far", "far2"}) REQUIRE(g.add_node(n));
    REQUIRE(g.add_edge("b", "base"));
    REQUIRE(g.add_edge("a", "base"));
    REQUIRE(g.add_edge("far", "a"));
    REQUIRE(g.add_edge("far2", "b"));
    CHECK_EQ(g.dependents("base"), (std::vector<std::string>{"a", "b", "far", "far2"}));
}

TEST(index_unique_postings_and_empty_cases) {
    SkillIndex ix;
    ix.add(0, "red red blue");
    REQUIRE(ix.postings("red") != nullptr);
    CHECK_EQ(*ix.postings("red"), (std::vector<std::size_t>{0}));
    CHECK_EQ(ix.word_count(), std::size_t{2});
    CHECK_EQ(ix.search("", 5), (std::vector<std::size_t>{}));
    CHECK_EQ(ix.search("missing", 5), (std::vector<std::size_t>{}));
    CHECK_EQ(ix.search("red", 0), (std::vector<std::size_t>{}));
}

TEST(index_tie_breaks_smaller_id) {
    SkillIndex ix;
    ix.add(0, "alpha");
    ix.add(1, "alpha");
    ix.add(2, "alpha");
    CHECK_EQ(ix.search("alpha", 2), (std::vector<std::size_t>{0, 1}));
}


TEST(heap_measure_top_k_vs_sort) {
    std::mt19937 rng(12345);
    std::vector<int> data(100000);
    for (int& x : data) x = static_cast<int>(rng());

    const auto t1 = std::chrono::steady_clock::now();
    volatile std::size_t keep1 = top_k(data, 10).size();
    const auto t2 = std::chrono::steady_clock::now();
    std::vector<int> copy = data;
    const auto t3 = std::chrono::steady_clock::now();
    std::sort(copy.begin(), copy.end(), std::greater<int>());
    volatile int keep2 = copy[0];
    const auto t4 = std::chrono::steady_clock::now();
    (void)keep1; (void)keep2;

    const double heap_ms = std::chrono::duration<double, std::milli>(t2 - t1).count();
    const double sort_ms = std::chrono::duration<double, std::milli>(t4 - t3).count();
    std::cout << "[measurement] top_k(100000,k=10): " << heap_ms
              << " ms; full sort: " << sort_ms << " ms\n";
}

TEST(bst_measure_sequential_vs_shuffled_height) {
    MemoryIndex seq;
    for (std::uint64_t i = 1; i <= 1000; ++i) REQUIRE(seq.insert({i, "x"}));

    std::vector<std::uint64_t> ids(1000);
    for (std::size_t i = 0; i < ids.size(); ++i) ids[i] = static_cast<std::uint64_t>(i + 1);
    std::mt19937 rng(309);
    std::shuffle(ids.begin(), ids.end(), rng);
    MemoryIndex shuffled;
    for (std::uint64_t id : ids) REQUIRE(shuffled.insert({id, "x"}));

    std::cout << "[measurement] BST height sequential 1..1000: " << seq.height()
              << "; shuffled: " << shuffled.height() << "\n";
}

TEST(index_measure_index_vs_linear) {
    for (std::size_t n : {std::size_t{100}, std::size_t{1000}, std::size_t{5000}}) {
        std::vector<std::string> docs;
        docs.reserve(n);
        SkillIndex ix;
        for (std::size_t i = 0; i < n; ++i) {
            std::string doc = "skill common word" + std::to_string(i % 97) +
                              " group" + std::to_string(i % 13);
            docs.push_back(doc);
            ix.add(i, doc);
        }

        constexpr int reps = 100;
        std::size_t sink = 0;
        const auto a = std::chrono::steady_clock::now();
        for (int r = 0; r < reps; ++r) sink += ix.search("common word42", 5).size();
        const auto b = std::chrono::steady_clock::now();
        for (int r = 0; r < reps; ++r) sink += linear_search(docs, "common word42", 5).size();
        const auto c = std::chrono::steady_clock::now();
        volatile std::size_t keep = sink; (void)keep;

        const double index_ms = std::chrono::duration<double, std::milli>(b - a).count() / reps;
        const double linear_ms = std::chrono::duration<double, std::milli>(c - b).count() / reps;
        std::cout << "[measurement] index docs=" << n << ": " << index_ms
                  << " ms/query; linear: " << linear_ms << " ms/query\n";
    }
}

int main(int argc, char** argv) { return mt::run_all(argc, argv); }
