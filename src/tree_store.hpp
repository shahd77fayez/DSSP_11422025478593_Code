// Approach 3: persistent tree with structural sharing (path copying).
// The tree is a treap: a binary search tree by key, and a heap by priority.
// The priority is a hash of the key, so the expected height is O(log N).
// A node is NEVER modified after it becomes part of a version.
#pragma once
#include <functional>
#include "store.hpp"

class TreeStore : public VersionStore {
    struct Node;
    using Ptr = std::shared_ptr<const Node>;
    struct Node {
        Key key;
        Value value;
        std::size_t priority;
        Ptr left, right;
    };
public:
    TreeStore() { roots_.push_back(nullptr); }          // version 0 = empty tree

    Version commit(Version parent, const Changes& changes) override {   // O(c log N) expected
        check(parent);
        Ptr root = roots_[parent];
        for (const auto& [key, value] : changes) root = insert(root, key, value);
        roots_.push_back(root);
        return add_version();
    }

    std::optional<Value> get(Version v, const Key& key) const override { // O(log N) expected
        check(v);
        const Node* n = roots_[v].get();
        while (n) {
            if (key == n->key) return n->value;
            n = (key < n->key) ? n->left.get() : n->right.get();
        }
        return std::nullopt;
    }

    // shared_ptr frees exactly the nodes that no other version uses.
    void release(Version v) override { VersionStore::release(v); roots_[v].reset(); }

    int height(Version v) const { check(v); return height(roots_[v]); }
    const void* root_address(Version v) const { check(v); return roots_[v].get(); }

private:
    // Returns the root of a new subtree. The old subtree stays exactly as it was.
    static Ptr insert(const Ptr& node, const Key& key, Value value) {
        if (!node)                                                     // new key: new leaf
            return std::make_shared<Node>(Node{key, value, std::hash<Key>{}(key), nullptr, nullptr});

        auto copy = std::make_shared<Node>(*node);                     // copy this node only
        if (key == node->key) {
            copy->value = value;
        } else if (key < node->key) {
            copy->left = insert(node->left, key, value);
            if (copy->left->priority > copy->priority) return rotate_right(copy);
        } else {
            copy->right = insert(node->right, key, value);
            if (copy->right->priority > copy->priority) return rotate_left(copy);
        }
        return copy;
    }
    // Rotations keep the search order and move the higher priority up.
    static Ptr rotate_right(const std::shared_ptr<Node>& top) {
        auto child = std::make_shared<Node>(*top->left);
        top->left = child->right;                                      // top is a new copy
        child->right = top;
        return child;
    }
    static Ptr rotate_left(const std::shared_ptr<Node>& top) {
        auto child = std::make_shared<Node>(*top->right);
        top->right = child->left;
        child->left = top;
        return child;
    }
    static int height(const Ptr& n) {
        return n ? 1 + std::max(height(n->left), height(n->right)) : 0;
    }
    std::vector<Ptr> roots_;                                           // roots_[v] = version v
};
