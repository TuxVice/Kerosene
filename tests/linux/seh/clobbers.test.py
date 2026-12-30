#!/usr/bin/env python3
"""
every __try in kerosene's sources: the locals written in its body and read after a fault must be volatile

on linux a __try is a __builtin_setjmp (linux/include/kero/seh.h). after a fault a local the body changed may hold
the value it had at the __try, so one read in the __except block or after it must be volatile, or be one reviewed
below. a local found here that isn't reviewed fails, and so does a review whose local is no longer found

usage: clobbers.test.py <src dir>
"""
import os
import re
import sys

# (file, local): why it's safe without volatile
REVIEWED = {
    ('bodyshape.cpp', 'ix'): 'only read when the body finished',
    ('heat_scan.h', 'n'): 'only read when the body finished',
    ('here_prices.cpp', 'db'): 'only read when the body finished',
    ('relationship.cpp', 'ok'): 'the __except block sets it',
    ('restricted.cpp', 'r'): 'only read when the body finished',
    ('vehmods.cpp', 'at'): 'only read when the body finished',
    ('vehperf.cpp', 'g_ok'): 'a global, not a local',
    ('wallet.cpp', 'n'): 'only read when the body finished',
    ('wallet.cpp', 'r'): 'only read when the body finished (faulted ? 4 : r)',
    ('drivetrain/vehicle_audio.cpp', 'result'): 'the __except block sets it',
}

KEYWORDS = set('''if else for while do switch case return break continue goto sizeof alignof decltype new delete this
true false nullptr static_cast reinterpret_cast const_cast dynamic_cast auto const volatile static constexpr int
unsigned float double bool char void long short struct class using namespace template typename'''.split())


def strip(s):
    """
    comments and string literals blanked out, same length so offsets hold

    @param s the source

    @returns {str} the code alone
    """
    out = list(s)
    i, n = 0, len(s)
    while i < n:
        if s.startswith('//', i):
            j = s.find('\n', i)
            j = n if j < 0 else j
            for k in range(i, j):
                out[k] = ' '
            i = j
        elif s.startswith('/*', i):
            j = s.find('*/', i + 2)
            j = n if j < 0 else j + 2
            for k in range(i, j):
                if s[k] != '\n':
                    out[k] = ' '
            i = j
        elif s[i] in '"\'':
            q = s[i]
            j = i + 1
            while j < n and s[j] != q:
                j += 2 if s[j] == '\\' else 1
            for k in range(i + 1, min(j, n)):
                out[k] = ' '
            i = j + 1
        else:
            i += 1
    return ''.join(out)


def block(s, at):
    """
    the {...} starting at or after a place

    @param s the code
    @param at where to look from

    @returns {tuple} its start and end
    """
    i = s.index('{', at)
    depth = 0
    for j in range(i, len(s)):
        if s[j] == '{':
            depth += 1
        elif s[j] == '}':
            depth -= 1
            if depth == 0:
                return i, j + 1
    raise ValueError('unbalanced braces')


def enclosing_function(s, at):
    """
    the innermost function or lambda body around a place: its { follows a ) (with qualifiers) or a ]

    @param s the code
    @param at the place

    @returns {int} where its { is
    """
    opens = []
    for i in range(at):
        if s[i] == '{':
            opens.append(i)
        elif s[i] == '}' and opens:
            opens.pop()
    for o in reversed(opens):
        head = s[max(0, o - 200):o].rstrip()
        for _ in range(2):
            head = re.sub(r'(const|noexcept|override|final|mutable|->\s*[\w:<>*&, ]+)\s*$', '', head).rstrip()
        if head.endswith(')') or head.endswith(']'):
            return o
    return opens[0] if opens else 0


def written(body):
    """
    the names a body assigns, increments or decrements (not through a pointer: *p = is p's target)

    @param body the code

    @returns {set} the names
    """
    names = set()
    lead = r'(?<![.\w>:*])'
    for m in re.finditer(lead + r'([A-Za-z_]\w*)\s*(?:\[[^\]]*\]\s*)*(?:[-+*/%&|^]|<<|>>)?=(?!=)', body):
        names.add(m.group(1))
    for m in re.finditer(lead + r'([A-Za-z_]\w*)\s*(?:\+\+|--)', body):
        names.add(m.group(1))
    for m in re.finditer(r'(?:\+\+|--)\s*([A-Za-z_]\w*)', body):
        names.add(m.group(1))
    for m in re.finditer(lead + r'([A-Za-z_]\w*)\s*\.\s*\w+(?:\s*\[[^\]]*\])?\s*(?:[-+*/%&|^]|<<|>>)?=(?!=)', body):
        names.add(m.group(1))
    return {n for n in names if n not in KEYWORDS}


def declared_in(text, name):
    return re.search(r'[\w>*&]\s+[*&]*\s*' + re.escape(name) + r'\s*(=|;|\{|\(|\[|,)', text) is not None


def declared_volatile(text, name):
    return re.search(r'\bvolatile\b[^;=(){}]*\b' + re.escape(name) + r'\s*(=|;|\{|\[|,)', text) is not None


def found(root):
    """
    every local that needs volatile or a review

    @param root the src folder

    @returns {dict} (file, local) to the first line of a __try it's under
    """
    out = {}
    for path, _, files in os.walk(root):
        for f in sorted(files):
            if not f.endswith(('.cpp', '.h', '.inl', '.inc')):
                continue
            p = os.path.join(path, f)
            rel = os.path.relpath(p, root).replace(os.sep, '/')
            s = strip(open(p, encoding='utf-8', errors='replace').read())
            for m in re.finditer(r'\b__try\b', s):
                b0, b1 = block(s, m.end())
                body = s[b0 + 1:b1 - 1]
                em = re.match(r'\s*__except\s*\(', s[b1:])
                if not em:
                    continue
                depth, j = 1, b1 + em.end()
                while depth:
                    depth += {'(': 1, ')': -1}.get(s[j], 0)
                    j += 1
                h0, _ = block(s, j)
                fo = enclosing_function(s, m.start())
                _, fend = block(s, fo)
                before = s[max(0, fo - 300):m.start()]  # the signature too: parameters are locals
                after = s[h0:fend]  # the handler and the rest of the function
                line = s.count('\n', 0, m.start()) + 1
                for name in sorted(written(body)):
                    if declared_in(body, name) or not declared_in(before, name) or declared_volatile(before, name):
                        continue
                    if re.search(r'\b' + re.escape(name) + r'\b', after):
                        out.setdefault((rel, name), line)
    return out


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), '../../../src')
    now = found(root)
    failed = False
    for (f, name), line in sorted(now.items()):
        if (f, name) not in REVIEWED:
            print(f'{f}:{line}: {name} is written in a __try and read after a fault: make it volatile')
            failed = True
    for (f, name) in sorted(REVIEWED):
        if (f, name) not in now:
            print(f'{f}: {name} is reviewed but no longer found: take it out of REVIEWED')
            failed = True
    print(f'{len(now)} found, {len(REVIEWED)} reviewed')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
