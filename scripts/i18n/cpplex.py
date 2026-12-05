# A C++ lexer for Bedrock's sources that keeps every token's place in the file, so that a tool can
# rewrite a literal where it stands. Comments are skipped, a preprocessor line is one token, and each
# token knows whether it sits in a developer-only block (#ifdef BEDROCK_DEV_TOOLS, #if 0).
import re

PUNCTS = ['<<=', '>>=', '->*', '...', '<=>', '<<', '>>', '->', '::', '==', '!=', '<=', '>=', '&&', '||', '++',
          '--', '+=', '-=', '*=', '/=', '%=', '&=', '|=', '^=', '.*']
STR_PREFIXES = {'L', 'u8', 'u', 'U', 'R', 'LR', 'u8R', 'uR', 'UR'}
SIMPLE_ESC = {'n': '\n', 't': '\t', 'r': '\r', '\\': '\\', '"': '"', "'": "'", 'a': '\a', 'b': '\b',
              'f': '\f', 'v': '\v', '?': '?', '0': '\0'}
NUM_RE = re.compile(r"(?:\d|\.\d)(?:[eEpP][+-]|[\w.'])*")
ID_RE = re.compile(r'[A-Za-z_]\w*')
HEX = '0123456789abcdefABCDEF'


class Tok:
    __slots__ = ('kind', 'text', 'pos', 'end', 'line', 'value', 'prefix', 'dev', 'raw', 'suffix')

    def __init__(self, kind, text, pos, end, line, dev=False):
        self.kind, self.text, self.pos, self.end, self.line, self.dev = kind, text, pos, end, line, dev
        self.value = None
        self.prefix = ''
        self.raw = False
        self.suffix = ''

    @property
    def wide(self):
        return self.kind == 'str' and self.prefix in ('L', 'LR')

    def __repr__(self):
        return f'Tok({self.kind},{self.text!r},{self.line})'


def decode(body):
    """The value of a literal's body with its escapes resolved (one Python character per code unit named)."""
    out = []
    i, n = 0, len(body)
    while i < n:
        c = body[i]
        if c != '\\':
            out.append(c)
            i += 1
            continue
        e = body[i + 1] if i + 1 < n else ''
        if e == 'x':
            j = i + 2
            while j < n and body[j] in HEX:
                j += 1
            out.append(chr(int(body[i + 2:j], 16)))
            i = j
        elif e in 'uU':
            k = 4 if e == 'u' else 8
            out.append(chr(int(body[i + 2:i + 2 + k], 16)))
            i += 2 + k
        elif e in '01234567':
            j = i + 1
            while j < n and j < i + 4 and body[j] in '01234567':
                j += 1
            out.append(chr(int(body[i + 1:j], 8)))
            i = j
        elif e in SIMPLE_ESC:
            out.append(SIMPLE_ESC[e])
            i += 2
        else:
            out.append(e)
            i += 2
    return ''.join(out)


def tokenize(src):
    toks = []
    i, n, line = 0, len(src), 1
    line_start = True
    pp_stack = []

    def in_dev():
        return any(pp_stack)

    while i < n:
        c = src[i]
        if c == '\n':
            line += 1
            i += 1
            line_start = True
            continue
        if c in ' \t\r\f\v':
            i += 1
            continue
        if c == '#' and line_start:
            j = i
            while j < n and src[j] != '\n':
                if src[j] == '\\' and j + 1 < n and src[j + 1] in '\r\n':
                    j += 1
                    if src[j] == '\r' and j + 1 < n and src[j + 1] == '\n':
                        j += 1
                    j += 1
                    continue
                if src.startswith('/*', j):
                    k = src.find('*/', j + 2)
                    j = n if k < 0 else k + 2
                    continue
                if src.startswith('//', j):
                    k = src.find('\n', j)
                    j = n if k < 0 else k
                    break
                j += 1
            text = src[i:j]
            d = re.sub(r'\s+', ' ', text.replace('\\\r\n', ' ').replace('\\\n', ' ')).strip()
            dm = re.match(r'#\s*(\w+)\s*(.*)', d)
            if dm:
                kw, rest = dm.group(1), dm.group(2)
                rest = re.sub(r'//.*', '', rest).strip()
                if kw in ('if', 'ifdef', 'ifndef'):
                    dev = False
                    if kw == 'ifdef' and rest.startswith('BEDROCK_DEV_TOOLS'):
                        dev = True
                    elif kw == 'if' and re.search(r'defined\s*\(?\s*BEDROCK_DEV_TOOLS', rest) and '!' not in rest:
                        dev = True
                    elif kw == 'if' and re.match(r'0\b', rest):
                        dev = True
                    pp_stack.append(dev)
                elif kw in ('else', 'elif'):
                    if pp_stack:
                        pp_stack[-1] = False
                elif kw == 'endif':
                    if pp_stack:
                        pp_stack.pop()
            t = Tok('pp', text, i, j, line, dev=in_dev())
            toks.append(t)
            line += text.count('\n')
            i = j
            continue
        line_start = False
        if src.startswith('//', i):
            j = src.find('\n', i)
            i = n if j < 0 else j
            continue
        if src.startswith('/*', i):
            j = src.find('*/', i + 2)
            j = n if j < 0 else j + 2
            line += src.count('\n', i, j)
            i = j
            continue
        m = ID_RE.match(src, i)
        if m:
            word = m.group(0)
            j = m.end()
            if word in STR_PREFIXES and j < n and src[j] == '"':
                tok, i, line = read_string(src, i, j, word, line, in_dev())
                toks.append(tok)
                continue
            if word in ('L', 'u8', 'u', 'U') and j < n and src[j] == "'":
                k = j + 1
                while k < n and src[k] != "'":
                    k += 2 if src[k] == '\\' else 1
                toks.append(Tok('char', src[i:k + 1], i, k + 1, line, dev=in_dev()))
                i = k + 1
                continue
            toks.append(Tok('id', word, i, j, line, dev=in_dev()))
            i = j
            continue
        if c == '"':
            tok, i, line = read_string(src, i, i, '', line, in_dev())
            toks.append(tok)
            continue
        if c == "'":
            k = i + 1
            while k < n and src[k] != "'":
                k += 2 if src[k] == '\\' else 1
            toks.append(Tok('char', src[i:k + 1], i, k + 1, line, dev=in_dev()))
            i = k + 1
            continue
        m = NUM_RE.match(src, i)
        if m and (c.isdigit() or c == '.'):
            toks.append(Tok('num', m.group(0), i, m.end(), line, dev=in_dev()))
            i = m.end()
            continue
        for p in PUNCTS:
            if src.startswith(p, i):
                toks.append(Tok('punct', p, i, i + len(p), line, dev=in_dev()))
                i += len(p)
                break
        else:
            toks.append(Tok('punct', c, i, i + 1, line, dev=in_dev()))
            i += 1
    return toks


def read_string(src, start, quote, prefix, line, dev):
    """A string literal starting at `start` with its opening quote at `quote`; a user-defined suffix
    (L"x"sv) is taken with it."""
    n = len(src)
    if 'R' in prefix:
        k = src.find('(', quote + 1)
        delim = src[quote + 1:k]
        endm = ')' + delim + '"'
        e = src.find(endm, k + 1)
        body = src[k + 1:e]
        end = e + len(endm)
        value = body
        raw = True
    else:
        k = quote + 1
        while k < n and src[k] != '"':
            k += 2 if src[k] == '\\' else 1
        body = src[quote + 1:k]
        end = k + 1
        value = decode(body)
        raw = False
    suffix = ''
    m = ID_RE.match(src, end)
    if m and m.group(0) in ('s', 'sv'):
        suffix = m.group(0)
        end = m.end()
    tok = Tok('str', src[start:end], start, end, line, dev=dev)
    tok.value, tok.prefix, tok.raw, tok.suffix = value, prefix, raw, suffix
    return tok, end, line + src.count('\n', start, end)


OPEN = {'(': ')', '[': ']', '{': '}'}
CLOSE = {')': '(', ']': '[', '}': '{'}


def code_tokens(toks):
    """The tokens without the preprocessor lines."""
    return [t for t in toks if t.kind != 'pp']


def match_right(toks, j):
    depth = 0
    n = len(toks)
    while j < n:
        tt = toks[j]
        if tt.kind == 'punct' and tt.text in OPEN:
            depth += 1
        elif tt.kind == 'punct' and tt.text in CLOSE:
            depth -= 1
            if depth == 0:
                return j
        j += 1
    return n - 1


def match_left(toks, j):
    depth = 0
    while j >= 0:
        tt = toks[j]
        if tt.kind == 'punct' and tt.text in CLOSE:
            depth += 1
        elif tt.kind == 'punct' and tt.text in OPEN:
            depth -= 1
            if depth == 0:
                return j
        j -= 1
    return 0


QUALIFIERS = {'const', 'noexcept', 'override', 'final', 'volatile', 'mutable'}
NOT_FUNCS = {'if', 'for', 'while', 'switch', 'catch', 'return', 'sizeof', 'decltype', 'alignof', 'static_assert'}


def function_of_brace(toks, k):
    """The name of the function whose body the brace at k opens, '<lambda>' for a lambda, or None."""
    j = k - 1
    while j >= 0 and toks[j].kind == 'id' and toks[j].text in QUALIFIERS:
        j -= 1
    m = j
    while m >= 0 and m > j - 12:
        if toks[m].kind == 'punct' and toks[m].text == '->':
            j = m - 1
            while j >= 0 and toks[j].kind == 'id' and toks[j].text in QUALIFIERS:
                j -= 1
            break
        if toks[m].kind == 'punct' and toks[m].text in (')', ';', '{', '}'):
            break
        m -= 1
    if j >= 0 and toks[j].kind == 'punct' and toks[j].text == ']':
        return '<lambda>'
    if j < 0 or not (toks[j].kind == 'punct' and toks[j].text == ')'):
        return None
    o = match_left(toks, j)
    # a constructor's initialiser list: name(args) : a(b), c(d) {
    p = o - 1
    guard = 0
    while p >= 1 and toks[p].kind == 'id' and toks[p - 1].kind == 'punct' and toks[p - 1].text in (',', ':') \
            and guard < 64:
        guard += 1
        if toks[p - 1].text == ':':
            if p - 2 >= 0 and toks[p - 2].kind == 'punct' and toks[p - 2].text == ')':
                o = match_left(toks, p - 2)
                p = o - 1
            break
        q = p - 2
        if q >= 0 and toks[q].kind == 'punct' and toks[q].text in (')', '}'):
            o2 = match_left(toks, q)
            p = o2 - 1
        else:
            break
    name_at = o - 1
    if name_at < 0:
        return None
    if toks[name_at].kind == 'punct' and toks[name_at].text == ']':
        return '<lambda>'
    if toks[name_at].kind != 'id' or toks[name_at].text in NOT_FUNCS:
        return None
    name = toks[name_at].text
    q = name_at
    while q - 2 >= 0 and toks[q - 1].kind == 'punct' and toks[q - 1].text == '::' and toks[q - 2].kind == 'id':
        name = toks[q - 2].text + '::' + name
        q -= 2
    if q - 1 >= 0 and toks[q - 1].kind == 'punct' and toks[q - 1].text == '~':
        name = '~' + name
    return name


def scopes(toks):
    """For every token: (the outermost named function around it or '', the kinds of the braces around it,
    innermost last). Kinds: 'ns' namespace, 'type' struct/class/union/enum, 'func', 'lambda', 'block' (a
    statement's block inside a function), 'init' (a braced initialiser)."""
    func_of = [''] * len(toks)
    kinds_of = [()] * len(toks)
    stack = []
    for k, t in enumerate(toks):
        if t.kind == 'punct' and t.text == '{':
            in_func = any(kind in ('func', 'lambda') for kind, _ in stack)
            kind, name = 'init', ''
            j = k - 1
            # what the statement before the brace begins with
            s = j
            depth = 0
            while s >= 0:
                tt = toks[s]
                if tt.kind == 'punct':
                    if tt.text in (')', ']'):
                        depth += 1
                    elif tt.text in ('(', '['):
                        if depth == 0:
                            break
                        depth -= 1
                    elif depth == 0 and tt.text in (';', '{', '}'):
                        break
                s -= 1
            head = toks[s + 1:k]
            head_ids = [h.text for h in head if h.kind == 'id']
            fn = function_of_brace(toks, k)
            prev = toks[j] if j >= 0 else None
            if not in_func:
                if 'namespace' in head_ids[:2] or (head_ids[:1] == ['extern'] and len(head) == 2):
                    kind = 'ns'
                elif fn and fn != '<lambda>':
                    kind, name = 'func', fn
                elif fn == '<lambda>':
                    kind = 'lambda'
                elif any(w in ('struct', 'class', 'union', 'enum') for w in head_ids) and \
                        not any(h.kind == 'punct' and h.text == '=' for h in head):
                    kind = 'type'
                else:
                    kind = 'init'
            else:
                if fn == '<lambda>':
                    kind = 'lambda'
                elif prev is not None and prev.kind == 'punct' and prev.text in (')', ';', '{', '}', ':'):
                    kind = 'block'
                elif prev is not None and prev.kind == 'id' and prev.text in ('else', 'do', 'try'):
                    kind = 'block'
                elif any(w in ('struct', 'class', 'union', 'enum') for w in head_ids) and \
                        not any(h.kind == 'punct' and h.text in ('=', '(') for h in head):
                    kind = 'type'
                else:
                    kind = 'init'
            stack.append((kind, name))
        funcs = [nm for kind, nm in stack if kind == 'func']
        func_of[k] = funcs[0] if funcs else ''
        kinds_of[k] = tuple(kind for kind, _ in stack)
        if t.kind == 'punct' and t.text == '}':
            if stack:
                stack.pop()
            funcs = [nm for kind, nm in stack if kind == 'func']
    return func_of, kinds_of


def statement_start(toks, k):
    """Index of the first token of the statement (or declaration) around token k, braces of initialisers
    and brackets looked through."""
    depth = 0
    j = k
    while j > 0:
        tt = toks[j - 1]
        if tt.kind == 'punct':
            if tt.text in (')', ']', '}'):
                depth += 1
            elif tt.text in ('(', '[', '{'):
                if depth == 0:
                    # an initialiser's or a call's opening: keep walking left through it
                    if tt.text == '{' and j - 2 >= 0 and toks[j - 2].kind == 'punct' and \
                            toks[j - 2].text in (')', ';', '{', '}') and not (
                            toks[j - 2].text == '{'):
                        break
                    j -= 1
                    continue
                depth -= 1
            elif tt.text == ';' and depth == 0:
                break
        j -= 1
    return j
