# What Bedrock's wide literals are, one by one: a text that reaches the screen, a piece of one, a key, or
# the developer's. wrap.py, catalogue.py and count.py share this; the lists beside it (never.tsv,
# tables.tsv) hold what no rule can see. Rules, in the order they are asked:
#   d  the file is the self-test's, a developer tool's or the Linux shim's; the literal sits in a
#      BEDROCK_DEV_TOOLS block, in a log line or in a ...ForShot hook
#   -  no letter in it (a separator, a number's format): nothing to translate
#   c  never.tsv names it; it is compared (== !=); it is an argument of a call that takes a name (a window
#      class, a file, a font, a search); it reads as an address, a path or a file name; it is a constant
#      expression
#   x  it cannot be wrapped as it stands: NULs inside (a file dialog's filter), joined to a macro's literal
#      by the compiler ("Version " BEDROCK_VERSION_W), an array's initialiser, a member's initialiser, a raw
#      or suffixed literal, a static table tables.tsv has no line for
#   a/b  everything else: tr() in a function, TR_NOOP() in a static or namespace-scope table
import fnmatch
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cpplex import tokenize, code_tokens, scopes, match_right  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))

DEV_DIRS = ('src/selftest/', 'src/dev/')
SHIM = ('src/linux/', 'include/win32/')
SHIM_FILES = {'include/GdiplusShim.h', 'include/Win32Shim.h', 'src/linux_gui_demo.cpp', 'src/linux_app.cpp',
              'src/linux_cli.cpp', 'src/LinuxCapture.cpp', 'include/Portability.h'}
# never read or written by these tools: its line ends and raw carriage returns are part of the program
UNTOUCHED = {'src/main.cpp', 'include/Lang.h', 'src/Lang.cpp'}

LOG = re.compile(r'\b(std\s*::\s*(cerr|cout|clog|wcerr|wcout|wclog)|printf|fprintf|wprintf|fwprintf|'
                 r'OutputDebugString[AW]?|puts|perror|logLine|logf|LOG_\w+|qDebug|qWarning|debugLog|dlog|traceLog)\b')

# Calls whose argument is a name, not a text: None = every argument, else the positions
KEY_CALLS = {
    'find': None, 'rfind': None, 'find_first_of': None, 'find_last_of': None, 'find_first_not_of': None,
    'compare': None, 'wcscmp': None, '_wcsicmp': None, 'wcsncmp': None, '_wcsnicmp': None, 'wcschr': None,
    'wcsstr': None, 'starts_with': None, 'ends_with': None,
    'CreateWindowExW': {1}, 'CreateWindowW': {0}, 'UnregisterClassW': None, 'RegisterClassW': None,
    'RegisterClassExW': None, 'FindWindowW': None, 'FindWindowExW': None, 'GetClassNameW': None,
    'OpenMutexW': None, 'CreateMutexW': None, 'CreateEventW': None, 'OpenEventW': None, 'LoadLibraryW': None,
    'GetModuleHandleW': None, 'GetEnvironmentVariableW': None, '_wgetenv': None, 'SetEnvironmentVariableW': None,
    'CreateFontW': None, 'firstAvailable': None, 'WinHttpOpen': None, 'openRequest': None,
    'WinHttpAddRequestHeaders': None, 'CryptProtectData': None, 'CryptUnprotectData': None, 'ShellExecuteW': None,
    'runningExes': None, 'processId': None, 'wcsftime': None, 'RegOpenKeyExW': None, 'RegSetValueExW': None,
    'RegQueryValueExW': None, 'RegDeleteValueW': None, 'RegCreateKeyExW': None, 'askForDataFile': {5},
    'sizeof': None, 'static_assert': None, '_countof': None, 'size': None, 'decltype': None,
}
KEY_FIELDS = {'lpszClassName', 'lpszMenuName', 'lpstrDefExt', 'lpstrFilter'}
ADDRESS = re.compile(r'^(?:[a-z][a-z0-9+.-]*://\S*|www\.\S+|[\w-]+(?:\.[\w-]+)*\.(?:com|org|net|space|io)(?:/\S*)?)$')
PATH = re.compile(r'^(?:\S*\\\S*|\*?\.[A-Za-z0-9]{1,8}|[\w .-]+\.(?:exe|dll|txt|png|jpg|jpeg|json|ini|cfg|log|csv|tsv|'
                  r'bedrock|zip|dat|lua))$')
PRINTF = re.compile(r'%(?:%|[-+#0]*(?:\*|\d+)?(?:\.(?:\*|\d+))?(?:hh|h|ll|l|L|z|j|t)?[diouxXeEfgGcsp])')
LETTER = re.compile(r'[^\W\d_]')
MACRO = re.compile(r'[A-Z][A-Z0-9_]*$')
DRAW_CALLS = {'DrawString', 'MeasureString', 'MeasureCharacterRanges', 'AddString', 'DrawDriverString'}
PRINT_CALLS = {'swprintf', 'swprintf_s', '_snwprintf', '_snwprintf_s', 'wsprintfW', 'StringCchPrintfW', 'printInto'}
WINDOW_CALLS = {'CreateWindowExW', 'CreateWindowW', 'SetWindowTextW', 'SetDlgItemTextW', 'MessageBoxW'}


def source_files(root):
    out = []
    for base in ('src', 'include'):
        for d, _, names in os.walk(os.path.join(root, base)):
            for nm in sorted(names):
                if nm.endswith(('.cpp', '.h')):
                    out.append(os.path.relpath(os.path.join(d, nm), root).replace('\\', '/'))
    return sorted(out)


def written(text):
    """A text as a language file writes it: \\n \\t \\\\, \\s for a space at its start or end, \\uXXXX for
    any other control character and for a # at its start (Bedrock reads a line that starts with # as a
    comment: "#crew-finder  ·  #help" would never be read)."""
    out = text.replace('\\', '\\\\').replace('\n', '\\n').replace('\t', '\\t')
    out = ''.join(c if ord(c) >= 32 else '\\u%04X' % ord(c) for c in out)
    if out.startswith('#'):
        out = '\\u0023' + out[1:]
    if out.startswith(' '):
        out = '\\s' + out[1:]
    if out.endswith(' ') and len(out) > 0:
        out = out[:-1] + '\\s'
    return out


def read_back(text):
    """written() undone, as Lang::unescaped reads it."""
    out = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if c != '\\' or i + 1 >= n:
            out.append(c)
            i += 1
            continue
        e = text[i + 1]
        if e == 'n':
            out.append('\n'); i += 2
        elif e == 't':
            out.append('\t'); i += 2
        elif e == 's':
            out.append(' '); i += 2
        elif e == '\\':
            out.append('\\'); i += 2
        elif e == 'u' and i + 5 < n and re.fullmatch(r'[0-9a-fA-F]{4}', text[i + 2:i + 6]) and \
                int(text[i + 2:i + 6], 16) != 0:
            out.append(chr(int(text[i + 2:i + 6], 16))); i += 6
        else:
            out.append(c); i += 1
    return ''.join(out)


def slots(text):
    """The {0} ... {9} of a text, sorted, as Lang::slots reads them: a translation may move them, not drop
    or add one"""
    return sorted(re.findall(r'\{[0-9]\}', text))


def placeholders(text):
    """A text's printf placeholders in their order, as Lang::placeholders gives them: each as it is written
    without its "%" (flags, width and precision too), "%%" for a doubled percent sign, "%n" and the like for a
    percent sign before a letter, digit, $ or * that is no placeholder, "%" for one that stands alone."""
    found = []
    i, n = 0, len(text)
    # [0-9], not \d: Lang::placeholders reads the ASCII digits only
    spec = re.compile(r'%([-+#0]*\*?[0-9]*(?:\.\*?[0-9]*)?[hlLzjt]*)(.?)', re.S)
    while i < n:
        if text[i] != '%':
            i += 1
            continue
        if i + 1 < n and text[i + 1] == '%':
            found.append('%%')
            i += 2
            continue
        m = spec.match(text, i)
        body, conversion = m.group(1), m.group(2)
        if conversion and conversion in 'diouxXeEfgGcsp':
            found.append(body + conversion)
            i = m.end()
        elif conversion and conversion.isascii() and (conversion.isalnum() or conversion in '$*'):
            found.append('%' + conversion)
            i += 1
        else:
            found.append('%')
            i += 1
    return found


class Never:
    """never.tsv: file (a glob, * for any) <TAB> text as written, or re:<pattern> <TAB> reason."""

    def __init__(self, path):
        self.rows = []
        if not os.path.exists(path):
            return
        with open(path, 'r', encoding='utf-8', newline='') as f:
            for no, line in enumerate(f.read().split('\n'), 1):
                if not line.strip() or line.startswith('#'):
                    continue
                cols = line.split('\t')
                if len(cols) < 3 or not cols[2].strip():
                    sys.exit(f'{path}:{no}: wants file<TAB>text<TAB>reason')
                text = cols[1]
                rule = re.compile(text[3:]) if text.startswith('re:') else read_back(text)
                self.rows.append([cols[0], rule, cols[2].strip(), 0, no])

    def reason(self, rel, value):
        for row in self.rows:
            if not fnmatch.fnmatchcase(rel, row[0]):
                continue
            hit = row[1].fullmatch(value) is not None if isinstance(row[1], re.Pattern) else row[1] == value
            if hit:
                row[3] += 1
                return row[2]
        return None


class Tables:
    """tables.tsv: where the table stands (a glob) <TAB> its name <TAB> its reads, ' | ' between them, each as
    the code has it with * for an index: MONTHS[*], INTRO_STEPS[*].heading, s.suit <TAB> the files the reads
    are in (a glob; left out: the table's own file)."""

    def __init__(self, path):
        self.rows = []
        if not os.path.exists(path):
            return
        with open(path, 'r', encoding='utf-8', newline='') as f:
            for no, line in enumerate(f.read().split('\n'), 1):
                if not line.strip() or line.startswith('#'):
                    continue
                cols = line.split('\t')
                if len(cols) < 3:
                    sys.exit(f'{path}:{no}: wants file<TAB>table<TAB>reads')
                reads = [self.pattern(r.strip()) for r in cols[2].split(' | ') if r.strip()]
                where = cols[3].strip() if len(cols) > 3 and cols[3].strip() else cols[0]
                self.rows.append({'file': cols[0], 'table': cols[1].strip(), 'reads': reads, 'where': where,
                                  'literals': 0, 'wrapped': 0, 'no': no})

    @staticmethod
    def pattern(read):
        return [t.text for t in code_tokens(tokenize(read))]

    def rule(self, rel, table):
        for row in self.rows:
            if row['table'] == table and fnmatch.fnmatchcase(rel, row['file']):
                return row
        return None

    def reads_in(self, rel):
        return [row for row in self.rows if fnmatch.fnmatchcase(rel, row['where'])]


class Lit:
    __slots__ = ('file', 'line', 'pos', 'end', 'value', 'parts', 'func', 'kinds', 'call', 'argno', 'prev', 'next',
                 'stmt', 'cls', 'action', 'kind', 'reason', 'wrapped', 'table', 'k', 'e', 'chain', 'how')

    def where(self):
        return f'{self.file}:{self.line}'


def enclosing(toks, k):
    """The call or brace a token stands directly in: (name, argument number, the opener's index, opener)."""
    depth = 0
    argno = 0
    j = k - 1
    while j >= 0:
        tt = toks[j]
        if tt.kind == 'punct':
            if tt.text in (')', ']', '}'):
                depth += 1
            elif tt.text in ('(', '[', '{'):
                if depth == 0:
                    name = ''
                    if j - 1 >= 0 and toks[j - 1].kind == 'id':
                        name = toks[j - 1].text
                    return name, argno, j, tt.text
                depth -= 1
            elif tt.text == ',' and depth == 0:
                argno += 1
            elif tt.text == ';' and depth == 0:
                return '', argno, -1, ';'
        j -= 1
    return '', argno, -1, 'file'


def statement(toks, kinds_of, k):
    """(first, last) token of the statement or declaration around k; an initialiser's braces belong to it."""
    depth = 0
    j = k
    while j > 0:
        tt = toks[j - 1]
        if tt.kind == 'punct':
            if tt.text in (')', ']', '}'):
                depth += 1
            elif tt.text in ('(', '[', '{'):
                if depth == 0:
                    if tt.text == '{' and kinds_of[j - 1][-1:] != ('init',):
                        break
                    j -= 1
                    continue
                depth -= 1
            elif tt.text == ';' and depth == 0:
                break
            elif tt.text == ':' and depth == 0 and j - 2 >= 0 and toks[j - 2].kind == 'id' and \
                    toks[j - 2].text in ('public', 'private', 'protected', 'default'):
                break
        j -= 1
    e = k
    depth = 0
    n = len(toks)
    while e < n - 1:
        tt = toks[e]
        if tt.kind == 'punct':
            if tt.text in ('(', '[', '{'):
                depth += 1
            elif tt.text in (')', ']', '}'):
                depth -= 1
                if depth < 0:
                    break
            elif tt.text == ';' and depth <= 0:
                break
        e += 1
    return j, e


def lambda_names(toks):
    """Names a file gives to lambdas: auto note = [&](...) {...}."""
    names = set()
    for i in range(len(toks) - 2):
        if toks[i].kind == 'id' and toks[i + 1].kind == 'punct' and toks[i + 1].text == '=' and \
                toks[i + 2].kind == 'punct' and toks[i + 2].text == '[':
            names.add(toks[i].text)
    return names


class Scan:
    """One file read: its text, tokens and literals."""

    def __init__(self, root, rel, never, tables):
        self.rel = rel
        with open(os.path.join(root, rel), 'r', encoding='utf-8', errors='surrogateescape', newline='') as f:
            self.src = f.read()
        all_toks = tokenize(self.src)
        self.macro_wide = sum(len(re.findall(r'\bL"', t.text)) for t in all_toks if t.kind == 'pp')
        self.toks = code_tokens(all_toks)
        self.func_of, self.kinds_of = scopes(self.toks)
        self.lambdas = lambda_names(self.toks)
        self.lits = []
        self.collect(never, tables)

    def collect(self, never, tables):
        toks = self.toks
        n = len(toks)
        k = 0
        while k < n:
            if toks[k].kind != 'str':
                k += 1
                continue
            e = k
            while e + 1 < n and toks[e + 1].kind == 'str':
                e += 1
            group = toks[k:e + 1]
            # (a narrow literal only in TR_NOOP: a text looked up where it is made wide, for the catalogue)
            noop = k >= 2 and toks[k - 1].text == '(' and toks[k - 2].text == 'TR_NOOP' and e + 1 < n and \
                toks[e + 1].text == ')'
            if not any(g.wide for g in group) and k >= 2 and toks[k - 1].text == '(' and toks[k - 2].text == 'TR_NOOP':
                # Its key in the catalogue is the literal's text sign by sign. With an escape ("\xC2\xB7"
                # is one sign for the compiler and two here), a sign beyond ASCII, or a macro joined to it,
                # the key would not be the text tr() is asked for, and a translation would never be found.
                raw = ''.join(g.text for g in group)
                if not noop or '\\' in raw or any(ord(c) > 126 for c in raw):
                    sys.exit(f'{self.rel}:{toks[k].line}: a narrow text in TR_NOOP is written as plain ASCII, '
                             'without an escape and without a macro beside it')
            if any(g.wide for g in group) or noop:
                self.lits.append(self.judge(k, e, never, tables))
            k = e + 1

    def judge(self, k, e, never, tables):
        toks = self.toks
        rel = self.rel
        group = toks[k:e + 1]
        lit = Lit()
        lit.file, lit.line, lit.pos, lit.end = rel, toks[k].line, toks[k].pos, group[-1].end
        lit.value = ''.join(g.value for g in group)
        lit.parts = len(group)
        lit.func = self.func_of[k]
        lit.kinds = self.kinds_of[k]
        lit.k, lit.e = k, e
        lit.prev = [t.text for t in toks[max(0, k - 4):k]]
        lit.next = [t.text for t in toks[e + 1:e + 4]]
        lit.wrapped = ''
        lit.table = ''
        lit.reason = ''
        # a wrapper already there: judge the literal as if it were not
        ok_, oe = k, e
        if len(lit.prev) >= 2 and lit.prev[-1] == '(' and lit.prev[-2] in ('tr', 'TR_NOOP') and lit.next[:1] == [')']:
            lit.wrapped = lit.prev[-2]
            ok_, oe = k - 2, e + 1
        name, argno, opener, okind = enclosing(toks, ok_)
        lit.call, lit.argno = name, argno
        sa, se = statement(toks, self.kinds_of, ok_)
        code = ' '.join('""' if t.kind == 'str' else t.text for t in toks[sa:se + 1])
        lit.stmt = code[:240]
        head = [t.text for t in toks[sa:ok_]]
        before = toks[ok_ - 1].text if ok_ > 0 else ''
        after = toks[oe + 1].text if oe + 1 < len(toks) else ''
        lit.chain = before in ('+', '<<', '+=') or after in ('+', '<<')
        value = lit.value
        piece = lit.chain or PRINTF.search(value) is not None or value[:1] == ' ' or value[-1:] == ' '
        lit.cls = 'b' if piece else 'a'
        static = (lit.func == '' and 'type' not in lit.kinds) or ('static' in head and lit.func != '')
        in_init = lit.kinds[-1:] == ('init',)
        lit.how = self.travel(lit, name, okind, head, static, in_init)

        def out(cls, action, kind, reason=''):
            if cls:
                lit.cls = cls
            lit.action, lit.kind, lit.reason = action, kind, reason
            return lit

        if rel.startswith(DEV_DIRS):
            return out('d', 'leave', 'the self-test or a developer tool')
        if rel.startswith(SHIM) or rel in SHIM_FILES:
            return out('d', 'leave', 'the Linux shim')
        if toks[k].dev:
            return out('d', 'leave', 'a BEDROCK_DEV_TOOLS block')
        if lit.func.endswith('ForShot'):
            return out('d', 'leave', 'a hook of the shot run')
        if not any(g.wide for g in group):
            return out('', 'leave', 'narrow', 'a narrow text in TR_NOOP: looked up where it is made wide (shownW)')
        if not LETTER.search(PRINTF.sub('', value)):
            return out('-', 'leave', 'no letter in it')
        why = never.reason(rel, value)
        if why:
            return out('c', 'leave', 'never.tsv', why)
        if before in ('==', '!=') or after in ('==', '!='):
            return out('c', 'leave', 'compared', before + ' ' + after)
        if name in KEY_CALLS and okind == '(' and (KEY_CALLS[name] is None or argno in KEY_CALLS[name]):
            return out('c', 'leave', 'argument of a call that takes a name', name)
        if name == 'firstAvailable' or (okind == '{' and opener > 1 and toks[opener - 1].text == '(' and
                                         toks[opener - 2].text in ('firstAvailable', 'processId')):
            return out('c', 'leave', 'argument of a call that takes a name', toks[opener - 2].text)
        if before == '=' and ok_ >= 2 and toks[ok_ - 2].text in KEY_FIELDS:
            return out('c', 'leave', 'a window class or file field', toks[ok_ - 2].text)
        if ADDRESS.match(value) or PATH.match(value):
            return out('c', 'leave', 'an address, a path or a file name')
        if 'constexpr' in head or 'case' in head[-2:]:
            return out('c', 'leave', 'a constant expression')
        if LOG.search(code):
            return out('d', 'leave', 'a log line')
        if '\0' in value:
            return out('', 'leave', 'x: NULs inside (a file dialog filter)')
        if (ok_ > 0 and toks[ok_ - 1].kind == 'id' and MACRO.match(before)) or \
                (oe + 1 < len(toks) and toks[oe + 1].kind == 'id'):
            return out('', 'leave', "x: joined to a macro's literal by the compiler (the version)")
        if any(g.raw or g.suffix or not g.wide for g in group):
            return out('', 'leave', 'x: a raw, suffixed or mixed literal')
        if before == '=' and ok_ >= 2 and toks[ok_ - 2].text == ']':
            return out('', 'leave', 'x: an array initialiser')
        if 'type' in lit.kinds and lit.func == '':
            return out('', 'leave', 'x: a member initialiser or default argument')
        if lit.func == '' and not in_init and before != '=':
            return out('', 'leave', 'x: a default argument at namespace scope')
        if static:
            table = self.table_name(sa, ok_)
            lit.table = table
            row = tables.rule(rel, table) if table else None
            if row is None:
                return out('', 'leave', 'x: a static table without a line in tables.tsv', table)
            row['literals'] += 1
            return out('', 'noop', 'TR_NOOP', table)
        return out('', 'tr', 'tr')

    def table_name(self, sa, k):
        """The name a declaration gives: the identifier before its '[' or '='."""
        toks = self.toks
        m = sa
        while m < k:
            t = toks[m]
            if t.kind == 'punct' and t.text == '{' and m > sa and                     any(x.text in ('struct', 'class', 'union') for x in toks[max(sa, m - 2):m]):
                m = match_right(toks, m) + 1   # the body of a struct declared with its table
                continue
            if t.kind == 'punct' and t.text in ('[', '=', '{') and m > sa and toks[m - 1].kind == 'id':
                return toks[m - 1].text
            m += 1
        return ''

    def travel(self, lit, name, okind, head, static, in_init):
        if static:
            return 'a static or namespace-scope table'
        if okind == '(' and name in DRAW_CALLS:
            return 'straight into DrawString / MeasureString'
        if okind == '(' and name in PRINT_CALLS:
            return 'a printf format'
        if okind == '(' and name in WINDOW_CALLS:
            return 'a window text (CreateWindow, SetWindowText)'
        if okind == '(' and name in self.lambdas:
            return 'an argument of a local lambda that draws or lists'
        if okind == '(' and name in ('wstring', 'basic_string'):
            return 'into a std::wstring (joined, assigned or returned)'
        if okind == '(' and name:
            return 'an argument of a helper or member function'
        if in_init:
            return 'a field of a local struct or list'
        if head[:1] == ['return'] or 'return' in head:
            return 'returned from a function'
        return 'into a std::wstring (joined, assigned or returned)'


def scan_tree(root, never=None, tables=None):
    never = never or Never(os.path.join(HERE, 'never.tsv'))
    tables = tables or Tables(os.path.join(HERE, 'tables.tsv'))
    scans = []
    for rel in source_files(root):
        if rel in UNTOUCHED:
            continue
        scans.append(Scan(root, rel, never, tables))
    return scans, never, tables
