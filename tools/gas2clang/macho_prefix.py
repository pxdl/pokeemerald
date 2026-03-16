#!/usr/bin/env python3
"""
macho_prefix.py - Add a prefix to all symbols in a Mach-O object file.

Replacement for `objcopy --prefix-symbol` which has bugs in GNU binutils
for Mach-O files. Reads a Mach-O object, prefixes all symbol names, and
writes the result back (in-place or to a new file).

Usage:
    macho_prefix.py [--prefix _] input.o [output.o]
"""
import argparse
import struct
import sys


# Mach-O constants
MH_MAGIC_64 = 0xFEEDFACF
LC_SYMTAB = 0x02


def read_u32(data, off):
    return struct.unpack_from('<I', data, off)[0]


def write_u32(data, off, val):
    struct.pack_into('<I', data, off, val)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('input', help='Input Mach-O object file')
    parser.add_argument('output', nargs='?', help='Output file (default: overwrite input)')
    parser.add_argument('--prefix', default='_', help='Prefix to add (default: _)')
    args = parser.parse_args()

    with open(args.input, 'rb') as f:
        data = bytearray(f.read())

    magic = read_u32(data, 0)
    if magic != MH_MAGIC_64:
        sys.exit(f'Not a 64-bit Mach-O file (magic: {magic:#x})')

    ncmds = read_u32(data, 16)
    # Walk load commands to find LC_SYMTAB
    off = 32  # size of mach_header_64
    symtab_off = strtab_off = strtab_size = nsyms = 0
    symtab_cmd_off = 0

    for _ in range(ncmds):
        cmd = read_u32(data, off)
        cmdsize = read_u32(data, off + 4)
        if cmd == LC_SYMTAB:
            symtab_cmd_off = off
            symtab_off = read_u32(data, off + 8)
            nsyms = read_u32(data, off + 12)
            strtab_off = read_u32(data, off + 16)
            strtab_size = read_u32(data, off + 20)
            break
        off += cmdsize
    else:
        sys.exit('No LC_SYMTAB found')

    # Read existing string table
    old_strtab = data[strtab_off:strtab_off + strtab_size]

    # Build new string table with prefixed names
    prefix = args.prefix.encode('ascii')
    nlist_size = 16  # sizeof(nlist_64)
    new_strings = bytearray()
    new_strings.append(0)  # index 0 is always empty string

    for i in range(nsyms):
        nlist_off = symtab_off + i * nlist_size
        strx = read_u32(data, nlist_off)  # n_strx
        n_type = data[nlist_off + 4]

        # Get original name
        end = old_strtab.index(0, strx)
        name = old_strtab[strx:end]

        # N_TYPE mask: bits 1-4 of n_type
        n_type_masked = n_type & 0x0E
        is_absolute = (n_type_masked == 0x02)  # N_ABS

        # Make absolute symbols local (clear N_EXT bit) to prevent duplicate symbol errors
        if is_absolute and (n_type & 0x01):
            data[nlist_off + 4] = n_type & ~0x01

        # Build new name with prefix (skip empty, already-prefixed, local, and absolute)
        if name and not name.startswith(prefix) and not name.startswith(b'.') and not is_absolute:
            new_strx = len(new_strings)
            new_strings.extend(prefix)
            new_strings.extend(name)
            new_strings.append(0)
        elif name:
            # Already has prefix — keep as-is
            new_strx = len(new_strings)
            new_strings.extend(name)
            new_strings.append(0)
        else:
            new_strx = 0

        # Update n_strx in nlist
        write_u32(data, nlist_off, new_strx)

    # Replace string table: append new strtab at end of file
    new_strtab_off = len(data)
    data.extend(new_strings)

    # Update LC_SYMTAB to point to new string table
    write_u32(data, symtab_cmd_off + 16, new_strtab_off)
    write_u32(data, symtab_cmd_off + 20, len(new_strings))

    out_path = args.output or args.input
    with open(out_path, 'wb') as f:
        f.write(data)


if __name__ == '__main__':
    main()
