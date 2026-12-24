// The sizes of an ISF shader's passes: their WIDTH and HEIGHT expressions, such as "$WIDTH/2".
// As the app's src/isf/IsfSize.cpp.

import type { IsfInput, IsfPass, IsfShader } from "./header.ts";

type Variables = Map<string, number>;

/**
 * The value of a size expression: numbers, $names from `variables`, + - * /, unary minus and
 * brackets. Null if it can't be worked out (a syntax error, an unknown $name, dividing by 0).
 */
export function evaluateSize(expression: string, variables: Variables): number | null {
    const reader = new SizeReader(expression, variables);
    const value = reader.readSum();
    return value !== null && reader.atEnd() ? value : null;
}

/** $WIDTH and $HEIGHT, and the shader's float, long and bool inputs at `values` or DEFAULT. */
export function sizeVariables(inputs: IsfInput[], values: Record<string, number>,
                              width: number, height: number): Variables {
    const variables: Variables = new Map();
    for (const input of inputs) {
        if (input.type === "float" || input.type === "long" || input.type === "bool")
            variables.set(input.name, values[input.name] ?? input.defaultValue[0] ?? 0);
    }
    variables.set("WIDTH", width);
    variables.set("HEIGHT", height);
    return variables;
}

/** The size `pass` draws at: its WIDTH and HEIGHT, rounded down and at least 1, or the whole
 *  render size where it has none or one can't be worked out. */
export function passSize(pass: IsfPass, variables: Variables): [number, number] {
    return [dimension(pass.width, variables, "WIDTH"), dimension(pass.height, variables, "HEIGHT")];
}

/** The first WIDTH or HEIGHT that can't be worked out, as written, or "" if all can. */
export function findBadSize(shader: IsfShader): string {
    const variables = sizeVariables(shader.inputs, {}, 1920, 1080);
    const expressions = shader.passes.flatMap((pass) => [pass.width, pass.height]);
    return expressions.find((text) => text && evaluateSize(text, variables) === null) ?? "";
}

function dimension(expression: string, variables: Variables, whole: string): number {
    const value = expression ? evaluateSize(expression, variables) : null;
    const size = value !== null && Number.isFinite(value) ? value : variables.get(whole)!;
    return Math.min(Math.max(Math.floor(size), 1), 16384);
}

/** Recursive descent: sum := product (+|- product)*, product := unary (*|/ unary)*,
 *  unary := -unary | +unary | ( sum ) | $name | number. */
class SizeReader {
    private at = 0;
    private readonly text: string;
    private readonly variables: Variables;

    constructor(text: string, variables: Variables) {
        this.text = text;
        this.variables = variables;
    }

    atEnd(): boolean {
        while (/\s/.test(this.text[this.at] ?? ""))
            ++this.at;
        return this.at >= this.text.length;
    }

    readSum(): number | null {
        let value = this.readProduct();
        for (let op = this.takeOneOf("+-"); value !== null && op; op = this.takeOneOf("+-")) {
            const right = this.readProduct();
            value = right === null ? null : op === "+" ? value + right : value - right;
        }
        return value;
    }

    private readProduct(): number | null {
        let value = this.readUnary();
        for (let op = this.takeOneOf("*/"); value !== null && op; op = this.takeOneOf("*/")) {
            const right = this.readUnary();
            const bad = right === null || (op === "/" && right === 0);
            value = bad ? null : op === "*" ? value * right : value / right;
        }
        return value;
    }

    private readUnary(): number | null {
        if (this.take("-")) {
            const value = this.readUnary();
            return value === null ? null : -value;
        }
        if (this.take("+"))
            return this.readUnary();

        if (this.take("(")) {
            const value = this.readSum();
            return value !== null && this.take(")") ? value : null;
        }
        if (this.take("$"))
            return this.variables.get(this.takeMatching(/[A-Za-z0-9_]/)) ?? null;

        const number = this.takeMatching(/[0-9.]/);
        return number && !Number.isNaN(Number(number)) ? Number(number) : null;
    }

    private take(char: string): boolean {
        const taken = !this.atEnd() && this.text[this.at] === char;
        this.at += taken ? 1 : 0;
        return taken;
    }

    private takeOneOf(chars: string): string {
        return [...chars].find((char) => this.take(char)) ?? "";
    }

    private takeMatching(pattern: RegExp): string {
        const start = this.at;
        while (this.at < this.text.length && pattern.test(this.text[this.at]))
            ++this.at;
        return this.text.slice(start, this.at);
    }
}
