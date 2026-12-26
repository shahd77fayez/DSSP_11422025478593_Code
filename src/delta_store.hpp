// Approach 2: every version stores only what changed, plus a link to its parent.
// Every k-th version along a chain also stores a full copy (checkpoint). k = 0: never.
#pragma once
#include <unordered_map>
#include "store.hpp"

class DeltaStore : public VersionStore {
    using Map = std::unordered_map<Key, Value>;
    struct Node {
        Version parent;                 // -1 for version 0
        int depth;                      // distance from version 0
        Map delta;                      // only the changed keys
        std::unique_ptr<Map> full;      // set only on checkpoints
    };
public:
    explicit DeltaStore(int checkpoint_every = 0) : k_(checkpoint_every) {
        nodes_.push_back({-1, 0, {}, std::make_unique<Map>()});
    }

    Version commit(Version parent, const Changes& changes) override {   // O(c), checkpoint: O(N)
        check(parent);
        Node node{parent, nodes_[parent].depth + 1, {}, nullptr};
        for (const auto& [key, value] : changes) node.delta[key] = value;
        nodes_.push_back(std::move(node));
        Version id = add_version();
        if (k_ > 0 && nodes_[id].depth % k_ == 0)
            nodes_[id].full = std::make_unique<Map>(rebuild(id));
        return id;
    }

    // Walk from v towards the root; the first place that knows the key is the newest value.
    std::optional<Value> get(Version v, const Key& key) const override { // O(chain length)
        check(v);
        for (Version cur = v; cur != -1; cur = nodes_[cur].parent) {
            const Node& n = nodes_[cur];
            const Map& m = n.full ? *n.full : n.delta;
            auto it = m.find(key);
            if (it != m.end()) return it->second;
            if (n.full) break;          // a full copy knows every key: stop here
        }
        return std::nullopt;
    }
    // release() is inherited: it only hides the version. Its delta stays in memory
    // because child versions may need it.

private:
    Map rebuild(Version v) const {      // collect the chain, then replay it oldest first
        std::vector<Version> path;
        Version cur = v;
        while (!nodes_[cur].full) { path.push_back(cur); cur = nodes_[cur].parent; }
        Map result = *nodes_[cur].full;
        for (auto it = path.rbegin(); it != path.rend(); ++it)
            for (const auto& [key, value] : nodes_[*it].delta) result[key] = value;
        return result;
    }
    int k_;
    std::vector<Node> nodes_;
};
