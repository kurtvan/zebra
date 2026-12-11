// Reads the Expression node's formula into terms (FieldExpression.hpp): a small recursive-descent parser,
// one function per level of precedence.

#include "field/FieldExpression.hpp"

#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace gv::field {

namespace {

using model::FieldOp;
using Kind = ExpressionTerm::Kind;

struct Function {
    const char* name;
    int arguments;
    FieldOp op;
};

constexpr Function kFunctions[] = {
    {"sin", 1, FieldOp::Sin},   {"cos", 1, FieldOp::Cos},     {"abs", 1, FieldOp::Abs},
    {"sign", 1, FieldOp::Sign}, {"floor", 1, FieldOp::Floor}, {"fract", 1, FieldOp::Fract},
    {"sqrt", 1, FieldOp::Sqrt}, {"exp", 1, FieldOp::Exp},     {"log", 1, FieldOp::Log},
    {"min", 2, FieldOp::Min},   {"max", 2, FieldOp::Max},     {"pow", 2, FieldOp::Pow},
    {"mod", 2, FieldOp::Mod},   {"atan2", 2, FieldOp::Atan2}, {"mix", 3, FieldOp::Mix},
};

constexpr const char kVariables[] = "xyzabc";

class Parser
{
public:
    explicit Parser(const std::string& text)
        : m_text(text)
    {
    }

    auto Run() -> ParsedExpression
    {
        const int last = Sum();
        SkipSpaces();

        if (last >= 0 && m_position < m_text.size())
            Fail("I didn't expect '" + std::string(1, m_text[m_position]) + "' here");

        if (!m_error.empty())
            return {{}, m_error};

        return {m_terms, {}};
    }

private:
    auto Fail(const std::string& message) -> int
    {
        if (m_error.empty())
            m_error = message + " (at character " + std::to_string(m_position + 1) + ")";
        return -1;
    }

    void SkipSpaces()
    {
        while (m_position < m_text.size() &&
               std::isspace(static_cast<unsigned char>(m_text[m_position])))
            ++m_position;
    }

    /// Whether the next character is `c`; if so, takes it.
    auto Accept(char c) -> bool
    {
        SkipSpaces();
        const bool found = m_position < m_text.size() && m_text[m_position] == c;
        m_position += found ? 1 : 0;
        return found;
    }

    auto Add(ExpressionTerm term) -> int
    {
        m_terms.push_back(term);
        return static_cast<int>(m_terms.size()) - 1;
    }

    auto Number(double value) -> int
    {
        return Add({.kind = Kind::Number, .number = value});
    }

    auto Operation(FieldOp op, int a, int b = -1, int c = -1) -> int
    {
        return Add({.kind = Kind::Operation, .op = op, .args = {a, b, c}});
    }

    auto IsNumber(int term) const -> bool
    {
        return term >= 0 && m_terms[static_cast<size_t>(term)].kind == Kind::Number;
    }

    auto ValueOf(int term) const -> double
    {
        return m_terms[static_cast<size_t>(term)].number;
    }

    /// term (+ term | - term)*
    auto Sum() -> int
    {
        int left = Product();
        while (left >= 0)
        {
            const bool plus = Accept('+');
            const bool minus = !plus && Accept('-');
            if (!plus && !minus)
                break;

            const int right = Product();
            left = right < 0 ? -1 : Operation(plus ? FieldOp::Add : FieldOp::Subtract, left, right);
        }
        return left;
    }

    /// unary (* unary | / number)*
    auto Product() -> int
    {
        int left = Unary();
        while (left >= 0)
        {
            const bool times = Accept('*');
            const bool divide = !times && Accept('/');
            if (!times && !divide)
                break;

            const int right = Unary();
            if (right < 0)
                return -1;

            left = times ? Operation(FieldOp::Multiply, left, right) : DivideBy(left, right);
        }
        return left;
    }

    /// `left / right`, as `left * (1 / right)`: only a number can be divided by.
    auto DivideBy(int left, int right) -> int
    {
        if (!IsNumber(right))
            return Fail("You can only divide by a number, like x / 2");

        if (ValueOf(right) == 0.0)
            return Fail("You can't divide by 0");

        return Operation(FieldOp::Multiply, left, Number(1.0 / ValueOf(right)));
    }

    /// -unary | power
    auto Unary() -> int
    {
        if (!Accept('-'))
            return Power();

        const int operand = Unary();
        if (operand < 0)
            return -1;

        if (IsNumber(operand))
            return Number(-ValueOf(operand));

        return Operation(FieldOp::Multiply, operand, Number(-1.0));
    }

    /// primary (^ unary)?
    auto Power() -> int
    {
        const int base = Primary();
        if (base < 0 || !Accept('^'))
            return base;

        const int exponent = Unary();
        return exponent < 0 ? -1 : Operation(FieldOp::Pow, base, exponent);
    }

    auto Primary() -> int
    {
        SkipSpaces();
        if (m_position >= m_text.size())
            return Fail("The formula stops too soon");

        const char c = m_text[m_position];
        if (std::isdigit(static_cast<unsigned char>(c)) || c == '.')
            return ReadNumber();

        if (std::isalpha(static_cast<unsigned char>(c)))
            return ReadName();

        if (Accept('('))
            return ReadBracketed();

        return Fail("I didn't expect '" + std::string(1, c) + "' here");
    }

    auto ReadBracketed() -> int
    {
        const int inside = Sum();
        if (inside >= 0 && !Accept(')'))
            return Fail("A bracket is never closed");
        return inside;
    }

    auto ReadNumber() -> int
    {
        const char* start = m_text.c_str() + m_position;
        char* end = nullptr;
        const double value = std::strtod(start, &end);

        if (end == start || !std::isfinite(value))
            return Fail("That isn't a number");

        m_position += static_cast<size_t>(end - start);
        return Number(value);
    }

    auto ReadName() -> int
    {
        const size_t begin = m_position;
        while (m_position < m_text.size() &&
               std::isalnum(static_cast<unsigned char>(m_text[m_position])))
            ++m_position;

        const std::string name = m_text.substr(begin, m_position - begin);
        if (name == "pi")
            return Number(3.14159265358979323846);
        if (name == "e")
            return Number(2.71828182845904523536);

        const bool isCall = Accept('(');
        if (isCall)
            return ReadCall(name, begin);

        const bool isVariable = name.size() == 1 && std::strchr(kVariables, name[0]) != nullptr;
        if (isVariable)
            return Add({.kind = Kind::Variable, .variable = name[0]});

        m_position = begin;
        return Fail("I don't know \"" + name + "\". Use x, y, z, a, b, c, pi or e");
    }

    auto ReadCall(const std::string& name, size_t begin) -> int
    {
        for (const Function& function : kFunctions)
        {
            if (name == function.name)
                return ReadArguments(function);
        }

        m_position = begin;
        return Fail("I don't know a function called \"" + name + "\"");
    }

    /// The arguments of `function`, up to its closing bracket.
    auto ReadArguments(const Function& function) -> int
    {
        std::array<int, 3> args{-1, -1, -1};
        for (int i = 0; i < function.arguments; ++i)
        {
            if (i > 0 && !Accept(','))
                return Fail(std::string(function.name) + " needs " +
                            std::to_string(function.arguments) + " numbers");

            args[static_cast<size_t>(i)] = Sum();
            if (args[static_cast<size_t>(i)] < 0)
                return -1;
        }

        if (!Accept(')'))
            return Fail(std::string(function.name) + " needs " +
                        std::to_string(function.arguments) + " number" +
                        (function.arguments > 1 ? "s" : "") + ", then a closing bracket");

        return Operation(function.op, args[0], args[1], args[2]);
    }

    std::string m_text;
    size_t m_position{0};
    std::vector<ExpressionTerm> m_terms;
    std::string m_error;
};

} // namespace

auto ParseExpression(const std::string& formula) -> ParsedExpression
{
    return Parser(formula).Run();
}

} // namespace gv::field
