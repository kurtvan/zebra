#pragma once

// Boxed<T>: a value kept on the heap, so a type can hold one of its own kind (a Group node's settings hold
// a whole Graph). It copies deeply and compares by value, like the T it holds.

#include <memory>

namespace gv::model {

/// A T on the heap with value semantics. T may be incomplete where Boxed<T> is declared; it must be complete
/// wherever a Boxed<T> is made, copied, compared or read.
template<class T>
class Boxed
{
public:
    Boxed() = default;

    Boxed(T value)
        : m_value(std::make_unique<T>(std::move(value)))
    {
    }

    Boxed(const Boxed& other)
        : m_value(other.m_value ? std::make_unique<T>(*other.m_value) : nullptr)
    {
    }

    Boxed(Boxed&&) noexcept = default;

    auto operator=(const Boxed& other) -> Boxed&
    {
        if (this != &other)
            m_value = other.m_value ? std::make_unique<T>(*other.m_value) : nullptr;
        return *this;
    }

    auto operator=(Boxed&&) noexcept -> Boxed& = default;

    ~Boxed() = default;

    /// The value: an empty T until one is set (or after a move).
    auto operator*() const -> const T&
    {
        static const T empty{};
        return m_value ? *m_value : empty;
    }

    auto operator*() -> T&
    {
        if (!m_value)
            m_value = std::make_unique<T>();
        return *m_value;
    }

    auto operator->() const -> const T*
    {
        return &**this;
    }

    auto operator->() -> T*
    {
        return &**this;
    }

    auto operator==(const Boxed& other) const -> bool
    {
        return **this == *other;
    }

private:
    std::unique_ptr<T> m_value;
};

} // namespace gv::model
