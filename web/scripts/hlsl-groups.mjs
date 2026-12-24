// Brackets a preset's HLSL so milkdrop-preset-converter reads it right. The converter's HLSL
// parser (hlslparser-js 0.1.1) gets the second operator of a chain wrong: `a * b * c` comes out
// as `bvec3(a * b) && bvec3(c)`, and the shader then doesn't compile. One operator per bracket
// it reads correctly, so this writes `(a * b) * c`. projectM's own parser has no such bug, so
// the brackets change nothing about what the preset means.
//
// It also gets the remainder of floats wrong: `time % 2` becomes `int(time) % 2`, which drops the
// fraction and won't compile beside a float. HLSL's fmod it reads right, as projectM reads both.

import { listIntNames } from "./shader-text.mjs";

const BINARY_PRIORITY = {
    "*": 10, "/": 10, "%": 10,
    "+": 9, "-": 9,
    "<<": 8, ">>": 8,
    "<": 7, ">": 7, "<=": 7, ">=": 7,
    "==": 6, "!=": 6,
    "&": 5, "^": 4, "|": 3, "&&": 2, "||": 1,
};

// Tokens that end one expression and start another at the same bracket depth.
const SEPARATORS = new Set([";", ",", "{", "}", "?", ":", "=", "+=", "-=", "*=", "/=", "%=",
    "&=", "|=", "^=", "<<=", ">>="]);
const SEPARATOR_WORDS = new Set(["return", "else", "case", "do"]);
const CLOSERS = { "(": ")", "[": "]" };

const INT_CAST = /^(?:\(\s*u?int\s*\)|u?int\s*\()/;
const INT_NUMBER = /^\d+[uUlL]*$/;

const TOKEN_PATTERN = new RegExp([
    /(?<space>\s+)/,
    /(?<comment>\/\/[^\n]*|\/\*[\s\S]*?\*\/)/,
    /(?<directive>#[^\n]*)/,
    /(?<number>(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?[fFhHlLuU]?)/,
    /(?<word>[A-Za-z_]\w*)/,
    /(?<symbol><<=|>>=|\+\+|--|[-+*/%&|^=!<>]=|&&|\|\||<<|>>|[^\s])/,
].map((part) => part.source).join("|"), "g");

// The converter's blur macros are chains themselves (`tex2D(...).xyz*scale1 + bias1`), so they
// are written out, bracketed, before the converter adds its own.
const BLUR_CALL = /\bGetBlur([123])\s*\(/g;
// A macro's body is pasted into the code as it is, so it's bracketed too.
const DEFINE_LINE = /^(\s*#define\s+\w+(?:\([^)]*\))?[ \t]+)(.*)$/gm;

/** `hlsl` with every chain of binary operators bracketed one operator at a time, and each
 *  remainder of floats written as fmod. */
export function groupOperatorChains(hlsl) {
    const intNames = listIntNames(hlsl);
    const text = expandBlurCalls(hlsl)
        .replace(DEFINE_LINE, (line, head, body) => head + groupCode(body, intNames));
    return groupCode(text, intNames);
}

function groupCode(text, intNames) {
    const edits = [];
    groupTokens(readTokens(text), 0, null, (items) => editExpression(items, intNames, edits));
    return applyEdits(text, edits);
}

/** Each GetBlurN(uv) written out as the converter's macro would be, with brackets. Calls in
 *  comments stay as they are. */
function expandBlurCalls(hlsl) {
    let text = hlsl;
    for (let match = BLUR_CALL.exec(text); match; match = BLUR_CALL.exec(text)) {
        if (isInComment(text, match.index))
            continue;

        const level = match[1];
        const argumentStart = match.index + match[0].length;
        const argumentEnd = findClosingBracket(text, argumentStart);
        const argument = text.slice(argumentStart, argumentEnd);
        const written = `((tex2D(sampler_blur${level},${argument}).xyz*scale${level})+bias${level})`;

        text = text.slice(0, match.index) + written + text.slice(argumentEnd + 1);
        BLUR_CALL.lastIndex = match.index + 1;
    }
    return text;
}

function isInComment(text, index) {
    const comments = text.matchAll(/\/\/[^\n]*|\/\*[\s\S]*?\*\//g);
    return [...comments].some((comment) => comment.index <= index && index < comment.index + comment[0].length);
}

function findClosingBracket(text, from) {
    let depth = 1;
    for (let i = from; i < text.length; ++i) {
        depth += text[i] === "(" ? 1 : text[i] === ")" ? -1 : 0;
        if (depth === 0)
            return i;
    }
    throw new Error("A GetBlur call in the preset's shader has no closing bracket.");
}

/** The tokens that matter, each with its kind, text and place; spaces and comments dropped. */
function readTokens(text) {
    const tokens = [];
    for (const match of text.matchAll(TOKEN_PATTERN)) {
        const kind = Object.keys(match.groups).find((name) => match.groups[name] !== undefined);
        if (kind !== "space" && kind !== "comment")
            tokens.push({ kind, text: match[0], start: match.index, end: match.index + match[0].length });
    }
    return tokens;
}

/**
 * Walks tokens from `index` until `closer` (or the end), giving each expression to `onExpression`.
 * Returns the index of the closer. An expression is a list of operands with binary operators
 * between them; an operand is everything else, brackets and calls included.
 */
function groupTokens(tokens, index, closer, onExpression) {
    let expression = [];
    let operand = null;
    let i = index;

    const finishOperand = () => {
        if (operand)
            expression.push(operand);
        operand = null;
    };
    const finishExpression = () => {
        finishOperand();
        onExpression(expression);
        expression = [];
    };

    for (; i < tokens.length && tokens[i].text !== closer; ++i) {
        const token = tokens[i];
        if (isSeparator(token)) {
            finishExpression();
            continue;
        }

        const isBinary = token.text in BINARY_PRIORITY && (operand !== null);
        if (isBinary) {
            finishOperand();
            expression.push({ operator: token.text, start: token.start });
            continue;
        }

        const firstToken = i;
        operand ??= { start: token.start, end: token.end, tokens: [] };
        if (token.text in CLOSERS)
            i = groupTokens(tokens, i + 1, CLOSERS[token.text], onExpression);

        operand.end = (tokens[i] ?? token).end;
        operand.tokens.push(...tokens.slice(firstToken, i + 1));
    }

    finishExpression();
    return i;
}

function isSeparator(token) {
    return SEPARATORS.has(token.text) || token.kind === "directive"
        || (token.kind === "word" && SEPARATOR_WORDS.has(token.text));
}

/** Notes the edits that make `items` (operand, operator, operand, ...) one operator deep, with
 *  no remainder of floats. */
function editExpression(items, intNames, edits) {
    if (items.length < 3)
        return;

    const tree = buildTree(items, { next: 0 }, 0);
    editNode(tree, true, intNames, edits);
}

/** Precedence climbing over `items`, from `cursor.next`, for operators above `minimum`. */
function buildTree(items, cursor, minimum) {
    let left = items[cursor.next++];
    while (cursor.next < items.length) {
        const operator = items[cursor.next];
        const priority = BINARY_PRIORITY[operator.operator];
        if (priority <= minimum)
            break;

        ++cursor.next;
        const right = buildTree(items, cursor, priority);
        left = { left, operator, right, start: left.start, end: right.end };
    }
    return left;
}

function editNode(node, isTop, intNames, edits) {
    if (!node.left)
        return;

    if (isFloatRemainder(node, intNames)) {
        edits.push({ at: node.start, text: "fmod(" }, { at: node.end, text: ")" });
        edits.push({ at: node.operator.start, text: ",", removed: 1 });
    } else if (!isTop) {
        edits.push({ at: node.start, text: "(" }, { at: node.end, text: ")" });
    }

    editNode(node.left, false, intNames, edits);
    editNode(node.right, false, intNames, edits);
}

function isFloatRemainder(node, intNames) {
    return node.operator.operator === "%" && !(isInt(node.left, intNames) && isInt(node.right, intNames));
}

/** Whether `node` is a whole number to HLSL: cast to one, or made of nothing but ints. */
function isInt(node, intNames) {
    if (node.left)
        return isInt(node.left, intNames) && isInt(node.right, intNames);

    const isCast = INT_CAST.test(node.tokens.slice(0, 3).map((token) => token.text).join(""));
    return isCast || node.tokens.every((token) => token.kind === "symbol"
        || INT_NUMBER.test(token.text) || intNames.has(token.text));
}

function applyEdits(text, edits) {
    let result = "";
    let done = 0;
    for (const edit of edits.sort(compareEdits)) {
        result += text.slice(done, edit.at) + edit.text;
        done = edit.at + (edit.removed ?? 0);
    }
    return result + text.slice(done);
}

/** By place. At one place, an expression's closing bracket comes before the operator after it;
 *  otherwise the sort keeps the order they were noted in, the outer expression's first. */
function compareEdits(a, b) {
    const isClosing = (edit) => Number(edit.text === ")");
    return a.at - b.at || isClosing(b) - isClosing(a);
}
