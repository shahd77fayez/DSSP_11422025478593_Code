// Approach 1: every version is a complete copy of the data.
#pragma once
#include <unordered_map>
#include "store.hpp"

class FullCopyStore : public VersionStore {
    using Map = std::unordered_map<Key, Value>;
public:
    FullCopyStore() { data_.push_back(std::make_unique<Map>()); }

    Version commit(Version parent, const Changes& changes) override {   // O(N . c)
        check(parent);
        auto next = std::make_unique<Map>(*data_[parent]);             // copy everything
        for (const auto& [key, value] : changes) (*next)[key] = value; // then change the copy
        data_.push_back(std::move(next));
        return add_version();
    }

    std::optional<Value> get(Version v, const Key& key) const override { // O(1) expected
        check(v);
        auto it = data_[v]->find(key);
        if (it == data_[v]->end()) return std::nullopt;
        return it->second;
    }

    void release(Version v) override {
        VersionStore::release(v);
        data_[v].reset();                                              // free the copy
    }

private:
    std::vector<std::unique_ptr<Map>> data_;                           // data_[v] = version v
};
