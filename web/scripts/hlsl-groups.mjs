// Brackets a preset's HLSL so milkdrop-preset-converter reads it right. The converter's HLSL
// parser (hlslparser-js 0.1.1) gets the second operator of a chain wrong: `a * b * c` comes out
// as `bvec3(a * b) && bvec3(c)`, and the shader then doesn't compile. One operator per bracket
// it reads correctly, so this writes `(a * b) * c`. projectM's own parser has no such bug, so
// the brackets change nothing about what the preset means.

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

/** `hlsl` with every chain of binary operators bracketed one operator at a time. */
export function groupOperatorChains(hlsl) {
    const text = expandBlurCalls(hlsl)
        .replace(DEFINE_LINE, (line, head, body) => head + groupCode(body));
    return groupCode(text);
}

function groupCode(text) {
    const inserts = [];
    groupTokens(readTokens(text), 0, null, inserts);
    return applyInserts(text, inserts);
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
 * Walks tokens from `index` until `closer` (or the end), bracketing each expression's chains.
 * Returns the index of the closer. An expression is a list of operands with binary operators
 * between them; an operand is everything else, brackets and calls included.
 */
function groupTokens(tokens, index, closer, inserts) {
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
        bracketExpression(expression, inserts);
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
            expression.push({ operator: token.text });
            continue;
        }

        operand ??= { start: token.start, end: token.end };
        if (token.text in CLOSERS)
            i = groupTokens(tokens, i + 1, CLOSERS[token.text], inserts);

        operand.end = (tokens[i] ?? token).end;
    }

    finishExpression();
    return i;
}

function isSeparator(token) {
    return SEPARATORS.has(token.text) || token.kind === "directive"
        || (token.kind === "word" && SEPARATOR_WORDS.has(token.text));
}

/** Notes the brackets that make `items` (operand, operator, operand, ...) one operator deep. */
function bracketExpression(items, inserts) {
    if (items.length < 5)
        return; // One operator or none: the converter reads it right.

    const tree = buildTree(items, { next: 0 }, 0);
    bracketInnerNodes(tree, true, inserts);
}

/** Precedence climbing over `items`, from `cursor.next`, for operators above `minimum`. */
function buildTree(items, cursor, minimum) {
    let left = items[cursor.next++];
    while (cursor.next < items.length) {
        const operator = items[cursor.next].operator;
        const priority = BINARY_PRIORITY[operator];
        if (priority <= minimum)
            break;

        ++cursor.next;
        const right = buildTree(items, cursor, priority);
        left = { left, right, start: left.start, end: right.end };
    }
    return left;
}

function bracketInnerNodes(node, isTop, inserts) {
    if (!node.left)
        return;

    if (!isTop)
        inserts.push({ at: node.start, text: "(" }, { at: node.end, text: ")" });

    bracketInnerNodes(node.left, false, inserts);
    bracketInnerNodes(node.right, false, inserts);
}

function applyInserts(text, inserts) {
    // From the end backwards, so earlier places stay put.
    let result = text;
    for (const insert of inserts.sort((a, b) => b.at - a.at))
        result = result.slice(0, insert.at) + insert.text + result.slice(insert.at);

    return result;
}
