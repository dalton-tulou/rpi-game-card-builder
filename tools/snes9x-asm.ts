// snes9x-asm.ts <src dir> <out dir>
//
// Copies Snes9x 2002's .c and .h files from <src dir> to <out dir> and makes
// their ARM inline assembly honest for a modern GCC. Many blocks advance
// registers they take as plain inputs ("r"), for example the screen and
// depth pointers in a pixel loop, and write memory without saying so. GCC 4
// let that pass; GCC 15 at -O3 keeps values in those registers across the
// block and crashes (Chrono Trigger in S9xUpdateScreen).
//
// In each block that names its operands, every "r" input becomes a "+r"
// operand on a fresh copy of its value, and "memory" joins the clobbers:
//
//   asm volatile ("..." : : [p] "r" (expr) : "r0");
//   ({ __typeof__(expr) asm_p = (expr); asm volatile ("..." : [p] "+r" (asm_p) : : "r0", "memory"); });
//
// Blocks with positional operands (%0) are left as they are. Everything is
// kept on its own line, so macros with line continuations stay intact.

import { mkdirSync, readdirSync, readFileSync, writeFileSync } from 'fs';
import { join } from 'path';

const [srcDir, outDir] = process.argv.slice(2);
if (!srcDir || !outDir) {
	console.error('usage: snes9x-asm.ts <src dir> <out dir>');
	process.exit(2);
}

/** Index just past the ')' that closes the '(' at `open`, skipping strings and comments */
function closing(s: string, open: number): number {
	let depth = 0;
	for (let i = open; i < s.length; i++) {
		const c = s[i];
		if (c === '"' || c === "'") {
			for (i++; i < s.length && s[i] !== c; i++) if (s[i] === '\\') i++;
		} else if (c === '/' && s[i + 1] === '*') {
			i = s.indexOf('*/', i + 2) + 1;
		} else if (c === '/' && s[i + 1] === '/') {
			i = s.indexOf('\n', i);
		} else if (c === '(') {
			depth++;
		} else if (c === ')' && --depth === 0) {
			return i + 1;
		}
	}
	throw new Error('unbalanced parentheses');
}

/** Splits at `sep` outside strings, brackets and parentheses */
function splitTop(s: string, sep: string): string[] {
	const parts: string[] = [];
	let depth = 0, start = 0;
	for (let i = 0; i < s.length; i++) {
		const c = s[i];
		if (c === '"' || c === "'") {
			for (i++; i < s.length && s[i] !== c; i++) if (s[i] === '\\') i++;
		} else if (c === '(' || c === '[') depth++;
		else if (c === ')' || c === ']') depth--;
		else if (c === sep && depth === 0) {
			parts.push(s.slice(start, i));
			start = i + 1;
		}
	}
	parts.push(s.slice(start));
	return parts;
}

/** Comments (some operand lists have commented-out operands) turned into spaces, strings kept */
function uncomment(s: string): string {
	let out = '';
	for (let i = 0; i < s.length; i++) {
		const c = s[i];
		if (c === '"' || c === "'") {
			const start = i;
			for (i++; i < s.length && s[i] !== c; i++) if (s[i] === '\\') i++;
			out += s.slice(start, i + 1);
		} else if (c === '/' && s[i + 1] === '*') {
			const e = s.indexOf('*/', i + 2);
			out += s.slice(i, e + 2).replace(/[^\n]/g, ' ');
			i = e + 1;
		} else if (c === '/' && s[i + 1] === '/') {
			const e = s.indexOf('\n', i);
			out += ' '.repeat((e < 0 ? s.length : e) - i);
			i = (e < 0 ? s.length : e) - 1;
		} else {
			out += c;
		}
	}
	return out;
}

// Whitespace including macro line continuations
const blank = (s: string) => s.replace(/\\\r?\n/g, '').trim() === '';
const flat = (s: string) => s.replace(/\\\r?\n/g, ' ').replace(/\s+/g, ' ').trim();

let changed = 0, skipped = 0;

function fix(text: string): string {
	const re = /\b(__asm__|asm)(\s+(__volatile__|volatile))?\s*\(/g;
	let out = '', last = 0;
	for (let m; (m = re.exec(text)); ) {
		const open = m.index + m[0].length - 1;
		const end = closing(text, open);
		const body = uncomment(text.slice(open + 1, end - 1));
		const parts = splitTop(body, ':');
		// A register variable (`__asm__ ("r7")`) or a block without inputs
		if (parts.length < 3) continue;
		re.lastIndex = end;
		const [template, outputs, inputs, clobbers = '', ...rest] = parts;
		if (/%[0-9]|%[a-zA-Z][0-9]/.test(template)) {
			skipped++;
			continue;
		}
		const decls: string[] = [];
		const newOutputs: string[] = [];
		const keptInputs: string[] = [];
		for (const op of blank(inputs) ? [] : splitTop(inputs, ',')) {
			const o = /^\s*(?:\\\n\s*)*\[(\w+)\]\s*"r"\s*\(([\s\S]*)\)\s*$/.exec(op.replace(/\\\r?\n/g, ' '));
			if (o) {
				const [, name, expr] = o;
				const e = flat(expr);
				decls.push(`__typeof__(${e}) asm_${name} = (${e});`);
				newOutputs.push(`[${name}] "+r" (asm_${name})`);
			} else {
				keptInputs.push(flat(op));
			}
		}
		const outs = [...(blank(outputs) ? [] : [flat(outputs)]), ...newOutputs].join(', ');
		const clob = blank(clobbers) ? '"memory"' : /"memory"/.test(clobbers) ? flat(clobbers) : `${flat(clobbers)}, "memory"`;
		// The template keeps its own lines (and continuations); the operands
		// go on its last line
		const asm = `${m[0]}${template}: ${outs} : ${keptInputs.join(', ')} : ${clob}${rest.map((r) => `: ${flat(r)}`).join('')})`;
		out += text.slice(last, m.index) + (decls.length > 0 ? `({ ${decls.join(' ')} ${asm}; })` : asm);
		last = end;
		changed++;
	}
	return out + text.slice(last);
}

mkdirSync(outDir, { recursive: true });
for (const f of readdirSync(srcDir).filter((f) => /\.[ch]$/.test(f))) {
	const text = readFileSync(join(srcDir, f), 'utf8');
	writeFileSync(join(outDir, f), /\basm\b|__asm__/.test(text) ? fix(text) : text);
}
console.log(`  ASM   ${changed} inline asm blocks made honest, ${skipped} left (positional operands)`);
