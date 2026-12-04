# ECE 309 Final Project — Design Log

## Project Setup and Tool Usage

For this project, I carried forward my own implementations from Project 2 and Project 3 where required by the final project specification. This included my `Conversation` and `SentinelScanner` implementations from Project 2 and my `ToolRegistry`, `Workspace`, and calculator evaluation code from Project 3.

I used course materials, the project specification, compiler diagnostics, CMake/CTest, sanitizers, and ChatGPT during development. ChatGPT was used to help interpret parts of the specification, explain data-structure concepts, reason through implementation approaches, review code for edge cases, identify likely causes of compiler or test failures, and suggest corrections during debugging. It was also used to compare my implementation against the required behavior and testing criteria described in the project specification.

This design log was also created with the assistance of ChatGPT. I used ChatGPT to help organize the required sections, summarize my implementation decisions, and present the project measurements and design reasoning in a clear written format. I reviewed the final design log to make sure it accurately represented the implementation and testing performed for the project.

I reviewed the code, tested the implementation, and verified the behavior using the provided and additional test cases. My final implementation passed the Project 2 regression tests, Project 3 tool-loop tests, final-project tests, and end-to-end tests.

---

## LRU Cache

The LRU cache combines an `std::unordered_map` with a manually implemented doubly linked list. The hash map stores a mapping from each key to its corresponding node, while the doubly linked list maintains recency. The head of the list is the most recently used entry, while the tail is the least recently used entry.

For a `get` hit on a node in the middle of the list, the node is first disconnected from its current neighbors. If the node is `X`, with previous node `P` and next node `N`, the pointer changes are:

    P->next = N
    N->prev = P

The node is then moved to the front:

    X->prev = nullptr
    X->next = head_
    head_->prev = X
    head_ = X

When `put` inserts a new item into a full cache, the tail is chosen as the eviction victim. The victim's key is removed from the unordered map, the tail pointer is moved to the previous node, the old tail is deleted, and the new node is inserted at the front of the list.

Both `get` and `put` are O(1). The unordered map finds the node directly without traversing the list, and moving, inserting, or removing a node only requires a constant number of pointer changes.

---

## Min-Heap and `top_k`

My `MinHeap` uses a vector to represent a complete binary tree. For an element at index `i`, the relationships are:

    left child  = 2i + 1
    right child = 2i + 2
    parent      = (i - 1) / 2

The `push` operation appends the new value to the end of the vector and sifts it upward while it should come before its parent. The `pop` operation saves the minimum element at the root, moves the final element into the root position, removes the old final element, and then sifts downward using the smaller child.

`top_k` keeps a min-heap containing at most `k` values. The smallest of the current top `k` values remains at the root, so a new value only replaces the root if it is better than the current minimum. Because each of the `n` items performs at most an O(log k) heap operation, the total complexity is O(n log k), instead of the O(n log n) required to sort the entire input.

For 100,000 values with `k = 10`, one test run measured approximately:

    top_k:     13.53 ms
    std::sort: 93.57 ms

The exact timing varies by machine, but the result shows the expected advantage of keeping only a small heap when `k` is much smaller than `n`.

---

## Binary Search Tree Memory Index

`MemoryIndex` is implemented as a pointer-based binary search tree ordered by memory ID. It supports insertion, lookup, removal, height calculation, in-order traversal, and clearing the tree.

Removal handles all three standard BST cases. A leaf is deleted directly. A node with one child is replaced by that child. A node with two children is replaced with its in-order successor, after which the successor is removed from its original position.

I also measured the effect of insertion order. Inserting IDs `1` through `1000` sequentially produced:

    height = 1000

Inserting the same IDs in shuffled order produced:

    height = 25

Sequential insertion causes the unbalanced BST to degenerate into a structure similar to a linked list because every new value is larger than the previous value. As a result, operations such as `find` can become O(n). Random insertion produces a much shorter tree and better average lookup behavior. A balanced structure such as an AVL tree would prevent this degeneration, but I kept the required basic unbalanced BST implementation.

---

## Dependency Graph

The dependency graph uses three-color depth-first search for skill loading order. A node can be white, gray, or black. White means the node has not yet been visited, gray means it is currently on the active DFS path, and black means it has been completely processed.

Three colors are necessary because reaching an already visited node does not always indicate a cycle. For example:

    a -> b
    a -> c
    b -> d
    c -> d

This graph is a diamond and does not contain a cycle. After `d` is completely processed through `b`, it becomes black. When DFS reaches `d` again through `c`, it can safely skip it. A cycle exists only when an edge reaches a gray node because that node is still part of the current path.

The `dependents` operation uses BFS on reversed dependency edges. BFS naturally processes nodes by distance, so direct dependents are found before indirect dependents. A visited set prevents infinite traversal when cycles exist.

---

## Skill Inverted Index

`SkillIndex` uses an inverted index that maps each distinct word to a posting list containing the IDs of documents that contain that word. During a search, the implementation only processes posting lists corresponding to the query words rather than scanning every document.

My measurements were approximately:

| Documents | Indexed Search | Linear Search |
|---:|---:|---:|
| 100 | 0.146 ms/query | 0.844 ms/query |
| 1,000 | 1.208 ms/query | 9.064 ms/query |
| 5,000 | 4.881 ms/query | 46.977 ms/query |

The indexed approach became increasingly faster relative to the linear scan as the number of documents increased because it avoided re-reading every document for each query.

---

## Threat Model

The default policy chain reduces several basic command risks. It blocks programs outside the allowlist, rejects specified dangerous argument patterns, asks for confirmation for selected programs, and uses a sliding-window rate limit. Commands are also simulated rather than actually executed.

However, this system is not a complete security sandbox. For example, an allowed interpreter such as `python3` can express behavior that a simple allowlist or substring check may not fully understand. The policy chain is therefore useful for demonstrating layered command authorization, but stronger isolation would be required for a production system.

---

## What I Would Design Differently

If I redesigned the project, I would separate repeated pointer and traversal operations into smaller private helper functions earlier in development. This would make the LRU cache and BST easier to reason about and reduce duplication in edge-case handling.

I would also consider using a balanced tree for the memory index in a production implementation. The required unbalanced BST demonstrates the effect of insertion order clearly, but an AVL tree would provide much more predictable search performance.
