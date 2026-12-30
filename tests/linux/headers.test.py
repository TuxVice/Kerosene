#!/usr/bin/env python3
"""
every <header> kerosene includes is read before _WIN32 is defined, or is one of linux/include's stand-ins

linux/include/kerosene_linux.h reads linux's own headers, then defines _WIN32. a system header kerosene includes that
isn't on its list would be read after that, and take its windows paths

usage: headers.test.py <kerosene folder>
"""
import os
import re
import sys

INCLUDE = re.compile(r'^\s*#\s*include\s*<([^>]+)>', re.M)


def includes(path):
    """
    the <headers> a file includes

    @param path the file

    @returns {set} their names
    """
    return set(INCLUDE.findall(open(path, encoding='utf-8', errors='replace').read()))


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), '../..')
    stand_ins = set()
    for path, _, files in os.walk(os.path.join(root, 'linux/include')):
        for f in files:
            stand_ins.add(os.path.relpath(os.path.join(path, f), os.path.join(root, 'linux/include')))
    read_first = includes(os.path.join(root, 'linux/include/kerosene_linux.h'))

    failed = False
    for top in ('src', 'include'):
        for path, _, files in os.walk(os.path.join(root, top)):
            for f in sorted(files):
                if not f.endswith(('.cpp', '.h', '.hpp', '.inl', '.inc')):
                    continue
                p = os.path.join(path, f)
                for name in sorted(includes(p)):
                    if name not in read_first and name not in stand_ins:
                        print(f'{os.path.relpath(p, root)}: <{name}> is not in linux/include/kerosene_linux.h')
                        failed = True
    print(f'{len(read_first)} read first, {len(stand_ins)} stand-ins')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
