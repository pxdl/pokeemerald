#!/usr/bin/env python3
"""
gas2clang.py - Preprocess GNU as (GAS) assembly for clang-as on macOS ARM64.

Resolves .include directives inline, strips @ comments, converts :: global
labels, and maps ELF section names to Mach-O equivalents. Output is a single
flat assembly file that clang-as can assemble.

Usage:
    gas2clang.py [-I dir ...] [-D SYM=VAL ...] input.s > output.s
    cat input.s | gas2clang.py [-I dir ...] > output.s
"""
import argparse
import os
import re
import sys

# Section name mappings (ELF → Mach-O)
SECTION_MAP = {
    '.rodata': '__DATA,__const',
}

# Regex patterns (compiled once)
RE_INCLUDE = re.compile(r'^\s*\.include\s+"([^"]+)"\s*(?:@.*)?$')
RE_AT_COMMENT = re.compile(r'^((?:[^"@]*"[^"]*")*[^"@]*)@(.*)$')
RE_GLOBAL_LABEL = re.compile(r'^([A-Za-z_][A-Za-z0-9_.]*)::(.*)')
RE_SECTION_RODATA = re.compile(r'(\.section)\s+\.rodata\b')
RE_SECTION_CUSTOM = re.compile(r'(\.section)\s+(\w+)\s*,\s*"([^"]*)"')


def strip_at_comment(line):
    """Remove @ comments, preserving @ inside string literals and \\@ macro counter.
    Also handles @*/ at end of /* block comments — close them properly."""
    # Preserve \@ (GAS macro invocation counter) before stripping @ comments
    line = line.replace('\\@', '\x00MACRO_AT\x00')
    m = RE_AT_COMMENT.match(line)
    if m:
        before = m.group(1).rstrip()
        # If stripping @ would leave an unclosed /*, close it
        if '/*' in before and '*/' not in before:
            before += ' */'
        line = before + '\n'
    return line.replace('\x00MACRO_AT\x00', '\\@')


def convert_global_label(line):
    """Convert 'label::' to '.globl label\\nlabel:' preserving trailing content."""
    m = RE_GLOBAL_LABEL.match(line)
    if m:
        label = m.group(1)
        rest = m.group(2).strip()
        comment = f' {rest}' if rest else ''
        return f'.globl {label}\n{label}:{comment}\n'
    return line


def convert_section(line):
    """Map ELF section directives to Mach-O equivalents."""
    # .section .rodata → .section __DATA,__const
    m = RE_SECTION_RODATA.search(line)
    if m:
        return RE_SECTION_RODATA.sub(r'\1 __DATA,__const', line)
    # .section name, "flags" → .section __DATA,__data
    m = RE_SECTION_CUSTOM.search(line)
    if m:
        return RE_SECTION_CUSTOM.sub(r'.section __DATA,__data', line)
    return line


RE_INT_SYMBOL = re.compile(r'^(\s*)\.(int|4byte)\s+([A-Za-z_][A-Za-z0-9_]*)\s*$')


def convert_pseudo_ops(line):
    """Convert GAS pseudo-ops to clang-as equivalents.
    Also promote .int SYMBOL to .quad SYMBOL for 64-bit pointer references,
    and upgrade .align 2 to .align 3 for 8-byte pointer alignment."""
    # Check for .int/.4byte with symbol operand (pointer reference needs 64-bit)
    m = RE_INT_SYMBOL.match(line)
    if m:
        indent, directive, symbol = m.group(1), m.group(2), m.group(3)
        return f'{indent}.quad {symbol}\n'
    line = line.replace('.4byte', '.int')
    line = line.replace('.2byte', '.short')
    # Upgrade alignment for 64-bit: .align 2 → .align 3
    stripped = line.lstrip()
    if stripped.startswith('.align 2'):
        line = line.replace('.align 2', '.align 3', 1)
    return line


def split_semicolons(line):
    """Split semicolon-separated statements into separate lines.
    clang-as has bugs with .set in semicolon-separated macro expansions."""
    if ';' not in line:
        return line
    # Don't split inside strings or CPP line markers
    if line.lstrip().startswith('#') or '"' in line:
        return line
    parts = line.split(';')
    return '\n'.join(p.strip() for p in parts if p.strip()) + '\n'


def process_line(line):
    """Apply all single-line transformations."""
    line = strip_at_comment(line)
    line = convert_global_label(line)
    line = convert_section(line)
    line = convert_pseudo_ops(line)
    line = split_semicolons(line)
    return line


def resolve_file(filepath, include_dirs, visited):
    """Recursively resolve .include directives and transform lines."""
    canon = os.path.realpath(filepath)
    if canon in visited:
        return  # skip circular includes
    visited.add(canon)

    with open(filepath, 'r') as f:
        for line in f:
            m = RE_INCLUDE.match(line)
            if m:
                inc_name = m.group(1)
                inc_path = find_include(inc_name, filepath, include_dirs)
                if inc_path:
                    yield from resolve_file(inc_path, include_dirs, visited)
                else:
                    # Can't resolve; leave the .include for the assembler
                    yield process_line(line)
            else:
                yield process_line(line)

    visited.discard(canon)  # allow re-include from different paths


def find_include(name, current_file, include_dirs):
    """Search for an include file in standard locations."""
    # 1. Relative to the directory of the current file
    current_dir = os.path.dirname(current_file)
    candidate = os.path.join(current_dir, name)
    if os.path.isfile(candidate):
        return candidate
    # 2. Each -I directory
    for d in include_dirs:
        candidate = os.path.join(d, name)
        if os.path.isfile(candidate):
            return candidate
    return None


def main():
    parser = argparse.ArgumentParser(description='GAS to clang-as preprocessor')
    parser.add_argument('input', nargs='?', default='-',
                        help='Input assembly file (default: stdin)')
    parser.add_argument('-I', dest='include_dirs', action='append', default=[],
                        help='Add include search directory')
    parser.add_argument('-D', dest='defines', action='append', default=[],
                        help='Define symbol (prepended as .set SYM, VAL)')
    parser.add_argument('--include', dest='force_includes', action='append',
                        default=[], help='Force-include file before input')
    args = parser.parse_args()

    out = sys.stdout

    # Emit defines as .set directives
    for d in args.defines:
        if '=' in d:
            sym, val = d.split('=', 1)
        else:
            sym, val = d, '1'
        out.write(f'.set {sym}, {val}\n')

    visited = set()

    # Process force-included files first
    for inc in args.force_includes:
        inc_path = None
        if os.path.isfile(inc):
            inc_path = inc
        else:
            for d in args.include_dirs:
                candidate = os.path.join(d, inc)
                if os.path.isfile(candidate):
                    inc_path = candidate
                    break
        if inc_path:
            for line in resolve_file(inc_path, args.include_dirs, visited):
                out.write(line)
        else:
            sys.stderr.write(f'gas2clang: warning: cannot find --include file: {inc}\n')

    if args.input == '-':
        # Stdin mode: process lines without .include resolution
        for line in sys.stdin:
            out.write(process_line(line))
    else:
        for line in resolve_file(args.input, args.include_dirs, visited):
            out.write(line)


if __name__ == '__main__':
    main()
