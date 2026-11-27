#include <gmock/gmock.h>

#include <algorithm>
#include <list>
#include <vector>

#include <qx/inplace_vector.h>

#include "inplace_vector_test_utils.h"

namespace
{

constexpr std::size_t kCapacity = 8;

using V = qx::inplace_vector<kCapacity, TrackedThrowy>;

V make_inplace(int n, int first)
{
    Fuse::budget = -1;
    V v;
    for (int i = 0; i < n; ++i)
        v.emplace_back(first + i);
    return v;
}

std::vector<TrackedThrowy> make_dyn(int n)
{
    std::vector<TrackedThrowy> v;
    v.reserve(n);
    for (int i = 0; i < n; ++i)
        v.emplace_back(i);
    return v;
}

V::iterator at(V& v, std::size_t i)
{
    return v.begin() + std::min(i, v.size());
}

struct Op
{
    using BinaryOp = void (*)(V&, V&);
    char const* name;
    BinaryOp run;
};

std::vector<Op> const& operations()
{
    // clang-format off
    static std::vector<Op> const all = {
        {"push_back", [](V& a, V&) { TrackedThrowy x(1); a.push_back(x); }},
        {"push_back&&", [](V& a, V&) { a.push_back(TrackedThrowy(1)); }},
        {"emplace_back", [](V& a, V&) { a.emplace_back(1); }},
        {"try_push_back", [](V& a, V&) { TrackedThrowy x(1); a.try_push_back(x); }},
        {"try_push_back&&", [](V& a, V&) { a.try_push_back(TrackedThrowy(1)); }},
        {"try_emplace_back", [](V& a, V&) { a.try_emplace_back(1); }},
        {"unchecked_push_back", [](V& a, V&) { TrackedThrowy x(1); if (a.size() < kCapacity) a.unchecked_push_back(x); }},
        {"unchecked_push_back&&", [](V& a, V&) { TrackedThrowy x(1); if (a.size() < kCapacity) a.unchecked_push_back(std::move(x)); }},
        {"unchecked_emplace_back", [](V& a, V&) { TrackedThrowy x(1); if (a.size() < kCapacity) a.unchecked_emplace_back(x); }},
        {"insert", [](V& a, V&) { TrackedThrowy x(1); a.insert(at(a, 1), x); }},
        {"insert&&", [](V& a, V&) { a.insert(at(a, 1), TrackedThrowy(1)); }},
        {"insert count", [](V& a, V&) { TrackedThrowy x(1); a.insert(at(a, 1), 3, x); }},
        {"insert count (past the tail)", [](V& a, V&) { TrackedThrowy x(1); a.insert(at(a, 1), 6, x); }},
        {"insert range", [](V& a, V&) { auto s = make_dyn(3); a.insert(at(a, 1), s.begin(), s.end()); }},
        {"emplace", [](V& a, V&) { a.emplace(at(a, 1), 5); }},
        {"erase", [](V& a, V&) { if (a.size() > 1) a.erase(a.begin() + 1); }},
        {"erase range", [](V& a, V&) { a.erase(at(a, 1), at(a, 3)); }},
        {"assign count", [](V& a, V&) { TrackedThrowy x(1); a.assign(6, x); }},
        {"assign range", [](V& a, V&) { auto s = make_dyn(6); a.assign(s.begin(), s.end()); }},
        {"resize", [](V& a, V&) { a.resize(7); }},
        {"resize value", [](V& a, V&) { TrackedThrowy x(1); a.resize(7, x); }},
        {"copy constructor", [](V& a, V&) { V c(a); /* NOLINT */ }},
        {"move constructor", [](V& a, V&) { V c(std::move(a)); }},
        {"copy assignment", [](V& a, V& b) { a = b; }},
        {"move assignment", [](V& a, V& b) { a = std::move(b); }},
        {"swap", [](V& a, V& b) { a.swap(b); }},
        {"count constructor", [](V&, V&) { V c(5); }},
        {"count value constructor", [](V&, V&) { TrackedThrowy x(1); V c(5, x); }},
        {"range constructor", [](V&, V&) { auto s = make_dyn(5); V c(s.begin(), s.end()); }},
        {"initializer list constructor", [](V&, V&) { V c{TrackedThrowy(1), TrackedThrowy(2), TrackedThrowy(3)}; }},
    };
    // clang-format on
    return all;
}

} // namespace

TEST(InplaceVectorExceptionSafety, EveryOperationKeepsTheVectorValidAtEveryThrowPoint)
{
    ASSERT_EQ(LifetimeTracker::alive(), 0);
    for (Op const& op : operations())
        for (int na : {0, 2, 5, 8})
            for (int nb : {0, 3, 8})
                for (int k = 0; k < 40; ++k)
                {
                    {
                        V a = make_inplace(na, 0);
                        V b = make_inplace(nb, 10);
                        Fuse::budget = k;
                        try
                        {
                            op.run(a, b);
                        }
                        catch (TestException const&)
                        {}
                        catch (std::length_error const&)
                        {}
                        Fuse::budget = -1;

                        EXPECT_EQ(LifetimeTracker::alive(), static_cast<long>(a.size() + b.size()))
                            << op.name << " na=" << na << " nb=" << nb << " k=" << k;
                        EXPECT_LE(a.size(), kCapacity);
                        EXPECT_LE(b.size(), kCapacity);
                    }
                    ASSERT_EQ(LifetimeTracker::alive(), 0)
                        << "leaked or destroyed twice: " << op.name << " na=" << na << " nb=" << nb << " k=" << k;
                }
}

TEST(InplaceVectorExceptionSafety, PushBackIsStrong)
{
    for (int n : {0, 3, 7})
    {
        for (int k = 0; k < 4; ++k)
        {
            V v = make_inplace(n, 0);
            Fuse::budget = k;
            try
            {
                TrackedThrowy x(1);
                v.push_back(x);
            }
            catch (TestException const&)
            {
                Fuse::budget = -1;
                ASSERT_EQ(v.size(), static_cast<std::size_t>(n));
                for (int i = 0; i < n; ++i)
                    EXPECT_EQ(v[static_cast<std::size_t>(i)].id(), i);
            }
            Fuse::budget = -1;
        }
    }
}

TEST(InplaceVectorExceptionSafety, kCapacityOverflowIsStrongForSizedInputs)
{
    V v = make_inplace(5, 0);
    TrackedThrowy x(1);
    auto big = make_dyn(5); // 5 new elements > 3 free slots
    std::list<TrackedThrowy> big_list(big.begin(), big.end());

    auto unchanged = [&]
    {
        ASSERT_EQ(v.size(), 5u);
        for (int i = 0; i < 5; ++i)
            EXPECT_EQ(v[static_cast<std::size_t>(i)].id(), i);
    };
    EXPECT_THROW(v.insert(v.begin() + 2, 4, x), std::length_error);
    unchanged();
    EXPECT_THROW(v.insert(v.begin() + 2, big.begin(), big.end()), std::length_error);
    unchanged();
    EXPECT_THROW(v.insert(v.begin() + 2, big_list.begin(), big_list.end()), std::length_error);
    unchanged();
    EXPECT_THROW(v.assign(kCapacity + 1, x), std::length_error);
    unchanged();
    EXPECT_THROW(v.resize(kCapacity + 1), std::length_error);
    unchanged();
}