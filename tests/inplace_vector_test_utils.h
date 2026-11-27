
#pragma once

#include <gmock/gmock.h>

#include <exception>
#include <memory>
#include <ostream>
#include <string>
#include <utility>

// -----------------------------------------------------------------------------
// Exception injection
// -----------------------------------------------------------------------------

struct TestException final : std::exception
{
    [[nodiscard]] char const* what() const noexcept override { return "TestException"; }
};

struct NoThrow
{
    static constexpr bool nothrow = true;

    static void tick() noexcept {}
};

struct Fuse
{
    static constexpr bool nothrow = false;

    static inline int budget = -1; // < 0: disarmed

    static void tick()
    {
        if (budget >= 0 && 0 == budget--)
            throw TestException{};
    }

    static void reset() noexcept { budget = -1; }
};

// -----------------------------------------------------------------------------
// Lifetime tracking
// -----------------------------------------------------------------------------

struct NoTracker
{
    static void on_construct() noexcept {}
    static void on_destroy() noexcept {}

    static int alive() noexcept { return 0; }
    static void reset() noexcept {}
};

struct LifetimeTracker
{
    static inline int live = 0;

    static void on_construct() noexcept { ++live; }
    static void on_destroy() noexcept { --live; }

    static int alive() noexcept { return live; }
    static void reset() noexcept { live = 0; }
};

// -----------------------------------------------------------------------------
// Instrumented non-trivially-copyable type
// -----------------------------------------------------------------------------

template <class Tracker, class ThrowPolicy>
struct BasicTracked
{
    static constexpr int moved_from = -1;

    BasicTracked(int i = 0) // NOLINT(*-explicit-constructor,*-explicit-conversions)
        : id_(i),
          heap_(40, 'x')
    {
        Tracker::on_construct();
    }

    BasicTracked(BasicTracked const& o)
        : id_(o.id_),
          heap_(o.heap_)
    {
        ThrowPolicy::tick();
        Tracker::on_construct();
    }

    BasicTracked(BasicTracked&& o) noexcept(ThrowPolicy::nothrow)
        : id_(o.id_),
          heap_(std::move(o.heap_))
    {
        ThrowPolicy::tick();
        o.id_ = moved_from;
        Tracker::on_construct();
    }

    BasicTracked& operator=(BasicTracked const& o)
    {
        ThrowPolicy::tick();

        if (this != &o)
        {
            id_ = o.id_;
            heap_ = o.heap_;
        }

        return *this;
    }

    BasicTracked& operator=(BasicTracked&& o) noexcept(ThrowPolicy::nothrow)
    {
        ThrowPolicy::tick();

        if (this != &o)
        {
            id_ = o.id_;
            heap_ = std::move(o.heap_);
            o.id_ = moved_from;
        }

        return *this;
    }

    ~BasicTracked() { Tracker::on_destroy(); }

    [[nodiscard]] auto id() const noexcept { return id_; }
    [[nodiscard]] auto is_moved_from() const noexcept { return id_ == moved_from; }

    static auto alive() noexcept { return Tracker::alive(); }
    static auto reset() noexcept { Tracker::reset(); }

private:
    int id_;
    std::string heap_;

    friend bool operator==(BasicTracked const& a, BasicTracked const& b) { return a.id_ == b.id_; }
    friend bool operator==(BasicTracked const& a, int b) { return a.id_ == b; }
    friend bool operator<(BasicTracked const& a, BasicTracked const& b) { return a.id_ < b.id_; }
    friend std::ostream& operator<<(std::ostream& os, BasicTracked const& t) { return os << t.id_; }
};

using Tracked = BasicTracked<LifetimeTracker, NoThrow>;
using Throwy = BasicTracked<NoTracker, Fuse>;
using TrackedThrowy = BasicTracked<LifetimeTracker, Fuse>;

// -----------------------------------------------------------------------------
// Trivially copyable, not default constructible
// -----------------------------------------------------------------------------

struct NoDefault
{
    explicit NoDefault(int v) noexcept
        : x_(v)
    {}

    [[nodiscard]] auto& x() const noexcept { return x_; }

private:
    int x_;
};

// -----------------------------------------------------------------------------
// Trivially copyable, but every default construction is observable
// -----------------------------------------------------------------------------

struct ConstructCounted
{
    ConstructCounted() { ++constructed_; }

    explicit ConstructCounted(int x)
        : v_(x)
    {
        ++constructed_;
    }

    static auto constructed() noexcept { return constructed_; }
    static auto reset() noexcept { constructed_ = 0; }

private:
    static inline int constructed_ = 0;

    int v_ = 7;
};

// -----------------------------------------------------------------------------
// Trivially destructible, but copy construction is user-provided and counted
// -----------------------------------------------------------------------------

struct CopyCounted
{
    CopyCounted(int i = 0) // NOLINT(*-explicit-constructor,*-explicit-conversions)
        : id_(i)
    {}
    CopyCounted(CopyCounted const& o)
        : id_(o.id_)
    {
        ++copies_;
    }
    CopyCounted& operator=(CopyCounted const&) = default;

    static auto copies() noexcept { return copies_; }
    static auto reset() noexcept { copies_ = 0; }

    [[nodiscard]] auto id() const noexcept { return id_; }

private:
    static inline int copies_ = 0;

    int id_;

    friend bool operator==(CopyCounted const& a, CopyCounted const& b) { return a.id_ == b.id_; }
    friend bool operator<(CopyCounted const& a, CopyCounted const& b) { return a.id_ < b.id_; }
};

// -----------------------------------------------------------------------------
// Trivially copy constructible/assignable, but move construction is user-provided
// -----------------------------------------------------------------------------

struct MoveCounted
{
    MoveCounted(int i = 0) // NOLINT(*-explicit-constructor,*-explicit-conversions)
        : id_(i)
    {}
    MoveCounted(MoveCounted const&) = default;
    MoveCounted(MoveCounted&& o) noexcept
        : id_(o.id_)
    {
        ++moves_;
    }
    MoveCounted& operator=(MoveCounted const&) = default;
    MoveCounted& operator=(MoveCounted&&) = default;
    ~MoveCounted() = default;

    static auto moves() noexcept { return moves_; }
    static auto reset() noexcept { moves_ = 0; }

    [[nodiscard]] auto id() const noexcept { return id_; }

private:
    static inline int moves_ = 0;

    int id_;

    friend bool operator==(MoveCounted const& a, MoveCounted const& b) { return a.id_ == b.id_; }
    friend bool operator<(MoveCounted const& a, MoveCounted const& b) { return a.id_ < b.id_; }
};

// -----------------------------------------------------------------------------
// Every copy/move construction throws
// -----------------------------------------------------------------------------

struct ThrowOnCopy
{
    ThrowOnCopy() = default;
    explicit ThrowOnCopy(int /*unused*/) {}
    ThrowOnCopy(ThrowOnCopy const& /*unused*/) { throw TestException{}; }
    ThrowOnCopy& operator=(ThrowOnCopy const&) = delete;
    ThrowOnCopy(ThrowOnCopy&& /*unused*/) noexcept(false) { throw TestException{}; }
    ThrowOnCopy& operator=(ThrowOnCopy&&) = delete;
    ~ThrowOnCopy() = default;
};

// -----------------------------------------------------------------------------
// Google Test lifetime verification
// -----------------------------------------------------------------------------

namespace intl_test
{

struct LiveCheck : ::testing::EmptyTestEventListener
{
    void OnTestEnd(::testing::TestInfo const& /*unused*/) override
    {
        if (Tracked::alive() != 0)
            ADD_FAILURE() << Tracked::alive() << " Tracked element(s) leaked or destroyed twice";

        Tracked::reset();

        if (TrackedThrowy::alive() != 0)
            ADD_FAILURE() << TrackedThrowy::alive() << " TrackedThrowy element(s) leaked or destroyed twice";

        TrackedThrowy::reset();
        Fuse::reset();
    }
};

inline bool const live_check_registered =
    (::testing::UnitTest::GetInstance()->listeners().Append(std::make_unique<LiveCheck>().release()), true);

} // namespace intl_test
