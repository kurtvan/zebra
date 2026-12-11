#pragma once

// The Expression node's formula, read into a tree of field maths. Pure: no GL, no graph. The compiler turns
// each term into the steps the Field maths node would make, so a formula is just those nodes written as text.
//
// A formula uses x, y, z (the point), a, b, c (the node's three field inputs), pi and e, the numbers, + - * /
// ^ and brackets, and these functions: sin cos abs sign floor fract sqrt exp log (one argument), min max pow
// mod atan2 (two) and mix (three). `^` and `pow` take the power of the absolute value, as Field maths' Pow does.
// A formula may divide only by a number (x / 2), since Field maths has no field division.

#include "model/Graph.hpp"

#include <array>
#include <string>
#include <vector>

namespace gv::field {

/// One term of a formula: a number, a variable (x y z a b c), or a Field maths operation of earlier terms.
struct ExpressionTerm
{
    enum class Kind
    {
        Number,
        Variable,
        Operation,
    };
    Kind kind{Kind::Number};
    double number{0.0};
    char variable{'x'};
    model::FieldOp op{model::FieldOp::Add};
    std::array<int, 3> args{-1, -1, -1}; //!< Earlier terms, by index.
};

/// A formula's terms, each after the terms it uses, so the last is the whole formula.
struct ParsedExpression
{
    std::vector<ExpressionTerm> terms;
    std::string error; //!< In plain words, with where it went wrong; empty if it read.
};

/// Reads `formula`. On an error `terms` is empty.
auto ParseExpression(const std::string& formula) -> ParsedExpression;

} // namespace gv::field
