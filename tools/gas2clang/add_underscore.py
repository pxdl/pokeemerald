#!/usr/bin/env python3
"""
add_underscore.py - Add leading underscore to symbol names in preprocessed assembly.

On macOS, C symbols have a leading underscore (_). Assembly symbols need to match.
This script adds _ to symbol-like identifiers (labels, extern refs) while preserving
assembly directives, constants (ALL_CAPS), macro names, and internal symbols.

Two-pass: first collects macro names, then transforms symbols.
"""
import re
import sys

# Assembly directives and keywords to never prefix
ASM_KEYWORDS = {
    'emit_ptr', 'inc',  # custom macros from asm.inc
    'enum_start', 'enum',
}

# Regex: identifier not preceded by . or \ (skip directives and macro params)
RE_MIXED_CASE_ID = re.compile(r'(?<![.\\])\b([A-Za-z_][A-Za-z0-9_]*)\b')


def is_symbol_like(name, macro_names):
    """Only match identifiers starting with capital L that would be treated
    as local symbols by Mach-O assembler. Everything else gets _ from macho_prefix.py."""
    if not name.startswith('L'):
        return False
    if len(name) <= 2:
        return False
    # Must have at least one lowercase letter (not ALL_CAPS constants)
    if name == name.upper():
        return False
    # Skip assembler temps
    if name.startswith('ltmp'):
        return False
    return True


def get_line_context(stripped):
    """All lines are candidates — we only prefix L-prefixed identifiers."""
    if stripped.startswith(('.incbin', '.section', '.macro ', '.endm')):
        return 'skip'
    return 'transform'


def transform_line(line, macro_names):
    """Add _ prefix to symbol-like identifiers on a line."""
    # Skip CPP line markers
    if line.startswith('#'):
        return line

    stripped = line.lstrip()
    ctx = get_line_context(stripped)

    if ctx == 'skip':
        return line
    if ctx == 'data':
        return line  # .byte/.short args are constants, not symbols

    result = []
    pos = 0

    for m in RE_MIXED_CASE_ID.finditer(line):
        name = m.group(1)
        start = m.start(1)

        # Check if inside a string literal
        quote_count = line[:start].count('"')
        if quote_count % 2 == 1:
            continue  # inside a string

        if is_symbol_like(name, macro_names):
            # Skip keyword arguments (name=value in macro invocations)
            end_pos = m.end(1)
            if end_pos < len(line) and line[end_pos] == '=':
                continue
            result.append(line[pos:start])
            result.append('_' + name)
            pos = end_pos

    result.append(line[pos:])
    return ''.join(result)


def main():
    lines = sys.stdin.readlines()

    # Pass 1: collect macro names
    macro_names = set()
    for line in lines:
        stripped = line.lstrip()
        if stripped.startswith('.macro '):
            parts = stripped.split()
            if len(parts) >= 2:
                # .macro name[:req] params...
                name = parts[1].split(':')[0]
                macro_names.add(name)

    # Pass 2: transform symbols
    for line in lines:
        sys.stdout.write(transform_line(line, macro_names))


if __name__ == '__main__':
    main()
