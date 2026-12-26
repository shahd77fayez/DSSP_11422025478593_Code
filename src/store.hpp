// Common interface for the three versioned key-value stores.
#pragma once
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using Version = int;
using Key = std::string;
using Value = int;
using Changes = std::vector<std::pair<Key, Value>>;   // later pairs win

// Rules (same for all stores):
//  * Version 0 always exists at the start and is empty.
//  * commit() makes a NEW version from any retained parent (this gives branching).
//  * A version never changes after it is created.
//  * get() returns "nothing" (std::nullopt) for a missing key.
//  * Using an unknown or released version throws std::out_of_range.
class VersionStore {
public:
    virtual ~VersionStore() = default;
    virtual Version commit(Version parent, const Changes& changes) = 0;
    virtual std::optional<Value> get(Version v, const Key& key) const = 0;

    // Update one key = a commit with one change.
    Version put(Version parent, const Key& key, Value value) { return commit(parent, {{key, value}}); }

    // Retention: every version is kept until release() is called on it.
    virtual void release(Version v) { check(v); retained_[v] = false; }

    std::vector<Version> versions() const {            // list the retained versions
        std::vector<Version> out;
        for (Version v = 0; v < (Version)retained_.size(); ++v)
            if (retained_[v]) out.push_back(v);
        return out;
    }

protected:
    void check(Version v) const {
        if (v < 0 || v >= (Version)retained_.size() || !retained_[v])
            throw std::out_of_range("unknown or released version");
    }
    Version add_version() { retained_.push_back(true); return (Version)retained_.size() - 1; }

private:
    std::vector<bool> retained_{true};                  // version 0
};
