#pragma once
#include <cstdint>
#include <vector>

class index_pool
{
private:
    using index_type = uint32_t;

    index_type next = 0;
    std::vector<index_type> pool;

public:
    index_type create_or_pop()
    {
        if (!pool.empty())
        {
            index_type i = pool.back();
            pool.pop_back();
            return i;
        }

        return next++;
    }

    void push(index_type i) { if (i < next) pool.push_back(i); }
    void clear() { pool.clear(); next = 0; }

    template <class Archive>
    void serialize(Archive& archive)
    {
        archive(next);
        archive(pool);
    }
};