#pragma once
#include <tsl/robin_map.h>

template <typename Key>
struct hash_key
{
    size_t hash;
    Key key;
};

template <typename Key>
using Hasher = std::hash<Key>;

template <typename Map, typename Key, typename Value>
class robin_map
{
private:
    Map map;
    Hasher<Key> hasher;

public:

    Value& at(const Key& key) 
    {
        auto it = map.find(key);
        if (it == map.end()) throw std::out_of_range("Key not found");
        return it.value();  // non-const iterator → Value&
    }

    const Value& at(const Key& key) const
    {
        auto it = map.find(key);
        if (it == map.end()) throw std::out_of_range("Key not found");
        return it.value();  // non-const iterator → Value&
    }

    Value& at(const Key& key, const size_t& hash)
    {
        auto it = map.find(key);
        if (it == map.end()) throw std::out_of_range("Key not found");
        return it.value();  // non-const iterator → Value&
    }

    const Value& at(const Key& key, const size_t& hash) const 
    {
        auto it = map.find(key);
        if (it == map.end()) throw std::out_of_range("Key not found");
        return it.value();  // non-const iterator → Value&
    }

    Value& at(const hash_key<Key>& hk)
    {
        auto it = map.find(hk.key, hk.hash);
        if (it == map.end()) throw std::out_of_range("Key not found");
        return it->second;  // const iterator → const Value&
    }

    const Value& at(const hash_key<Key>& hk) const 
    {
        auto it = map.find(hk.key, hk.hash);
        if (it == map.end()) throw std::out_of_range("Key not found");
        return it->second;  // const iterator → const Value&
    }

    template <typename... Args>
    hash_key<Key> emplace(const Key& key, Args&&... args) {
        auto [it, inserted] = map.emplace(key, Value(std::forward<Args>(args)...));
        return hash_key<Key>{ hasher(key), it->first };
    }

	void clear() { map.clear(); }
    void reserve(std::size_t n) { map.reserve(n); }
    size_t size() const { return map.size(); }
    decltype(auto) find(const Key& key) { return map.find(key); }
    decltype(auto) find(const Key& key) const { return map.find(key); }
    decltype(auto) find(const Key& key, const size_t& hash) { return map.find(key, hash); }
    decltype(auto) find(const Key& key, const size_t& hash) const { return map.find(key, hash); }
    decltype(auto) find(const hash_key<Key>& hk) { return map.find(hk.key, hk.hash); }
    decltype(auto) find(const hash_key<Key>& hk) const { return map.find(hk.key, hk.hash); }
	decltype(auto) erase(const Key& key) { return map.erase(key); }
    decltype(auto) begin() { return map.begin(); }
    decltype(auto) end() { return map.end(); }
    decltype(auto) begin() const { return map.begin(); }
    decltype(auto) end()   const { return map.end(); }

    auto key(const Key& key) const { return hash_key<Key>{ hasher(key), key }; }

    Value& operator[](const Key& key) { return map[key]; }
};

// 汎用ハッシュマップ
template <typename Key, typename Value>
using hash_map = robin_map<tsl::robin_map<Key, Value>, Key, Value>;

// ハッシュ計算コストが高いキー型向け
template <typename Key, typename Value>
using store_hash_map = robin_map<tsl::robin_map<Key, Value, Hasher<Key>, std::equal_to<Key>, std::allocator<std::pair<Key, Value>>, true>, Key, Value>;
