# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Braden Bowdish
# Writes nvse_cmds.inc: interface facts from xNVSE's sources (git clone https://github.com/xNVSE/NVSE)
# usage: python3 nvse_table.py NVSE/nvse/nvse > nvse_cmds.inc
# Interface facts: each command's opcode, name, alias, whether it needs a reference, its parser
# kind and its parameter types. No implementation code is taken.
import re, glob, os, sys
root = sys.argv[1]
src = {f: open(f, errors='replace').read() for f in glob.glob(root + '/**/*.[ch]*', recursive=True)}
allsrc = '\n'.join(src.values())
allsrc = re.sub(r'//[^\n]*', '', allsrc)
fmt = re.search(r'#define FORMAT_STRING_PARAMS\s*\\\n(.*?)(?<!\\)\n', allsrc, re.S)
if fmt: allsrc = allsrc.replace('FORMAT_STRING_PARAMS', fmt.group(1).replace('\\\n', '\n'))
# param type enum
ptype = {}
for m in re.finditer(r'(kParamType_\w+)\s*=\s*(0x[0-9A-Fa-f]+|\d+)', allsrc): ptype.setdefault(m.group(1), int(m.group(2), 0))
# ParamInfo arrays
arrays = {}
for m in re.finditer(r'ParamInfo\s+(\w+)\s*\[[^\]]*\]\s*=\s*\{(.*?)\};', allsrc, re.S):
    items = re.findall(r'\{\s*"[^"]*"\s*,\s*(kParamType_\w+|0x[0-9a-fA-F]+|\d+)\s*,\s*(\w+)\s*\}', m.group(2))
    if not items:   # the same entries written with designated initializers
        items = re.findall(r'\{\s*\.typeStr\s*=\s*"[^"]*"\s*,\s*\.typeID\s*=\s*(kParamType_\w+|0x[0-9a-fA-F]+|\d+)\s*,\s*\.isOptional\s*=\s*(\w+)\s*,?\s*\}', m.group(2))
    arrays[m.group(1)] = [(ptype.get(t, None) if t.startswith('k') else int(t, 0), o not in ('0', 'false')) for t, o in items]
# command definitions: macro -> (name, alt, ref, params symbol, parser)
MAC = {
 'DEFINE_COMMAND': lambda a: (a[0], '', a[2], a[4], 'default'),
 'DEFINE_CMD': lambda a: (a[0], '', a[2], a[3], 'default'),
 'DEFINE_CMD_ALT': lambda a: (a[0], a[1], a[3], a[5], 'default'),
 'DEFINE_CMD_ALIAS': lambda a: (a[0], a[1], a[3], a[4], 'default'),
 'DEFINE_CMD_ALT_EXP': lambda a: (a[0], a[1], a[3], a[4], 'expr'),
 'DEFINE_COMMAND_EXP': lambda a: (a[0], '', a[2], a[3], 'expr'),
 'DEFINE_CMD_VER_EXP': lambda a: (a[0], '', a[2], a[3], 'expr'),
 'DEFINE_CMD_FULL': lambda a: (a[0], a[1], a[3], a[5], 'expr' if 'Expression' in a[6] else ('default' if 'Default' in a[6] else 'custom:' + a[6])),
 'DEFINE_CMD_ALT_COND': lambda a: (a[0], a[1], a[3], a[4], 'default'),
 'DEFINE_CMD_COND': lambda a: (a[0], '', a[2], a[3], 'default'),
 'DEFINE_CMD_ALT_COND_ANY': lambda a: (a[0], a[1], a[3], a[4], 'expr' if 'Expression' in a[5] else 'default'),
 'DEFINE_GET_INV_COND': lambda a: (a[0], a[1], '0', 'kParams_OneOptionalObjectID', 'default'),
 'DEFINE_GET_INV': lambda a: (a[0], a[1], '0', 'kParams_OneOptionalObjectID', 'default'),
 'DEFINE_SET_INV_INT': lambda a: (a[0], a[1], '0', 'kParams_OneInt_OneOptionalObjectID', 'default'),
 'DEFINE_SET_INV_FLOAT': lambda a: (a[0], a[1], '0', 'kParams_OneFloat_OneOptionalObjectID', 'default'),
 'DEFINE_SET_INV_MAGIC': lambda a: (a[0], a[1], '0', 'kParams_OneMagicItem_OneOptionalObjectID', 'default'),
 'DEFINE_GET_OBJ': lambda a: (a[0], a[1], '0', 'kParams_OneOptionalObject', 'default'),
 'DEFINE_GET_FORM': lambda a: (a[0], a[1], '0', 'kParams_OneOptionalForm', 'default'),
 'DEFINE_GET_FORM_COND': lambda a: (a[0], a[1], '0', 'kParams_OneOptionalForm', 'default'),
 'DEFINE_SET_CUR_FLOAT': lambda a: (a[0], a[1], '1', 'kParams_SetEquippedFloat', 'default'),
 'DEFINE_INPUT': lambda a: (a[0], a[1], '0', 'kParams_OneInt', 'default'),
}
defs = {}
def calls():
    for m in re.finditer(r'^\s*(DEFINE_[A-Z_]+)\s*\(', allsrc, re.M):
        i = m.end(); d = 1; q = False
        while i < len(allsrc) and d:
            ch = allsrc[i]
            if ch == '"': q = not q
            elif not q and ch == '(': d += 1
            elif not q and ch == ')': d -= 1
            i += 1
        yield m.group(1), ' '.join(allsrc[m.end():i - 1].split())
class M:
    def __init__(s, a, b): s.a = a; s.b = b
    def group(s, i): return s.a if i == 1 else s.b
for mac, body_ in calls():
    m = M(mac, body_)
    mac = m.group(1)
    if mac not in MAC: continue
    args = [x.strip() for x in m.group(2).split(',')]
    # descriptions may contain commas: name and alias are first; the rest is located from the end
    k = MAC[mac]
    n = {'DEFINE_COMMAND':5,'DEFINE_CMD':4,'DEFINE_CMD_ALT':6,'DEFINE_CMD_ALIAS':5,'DEFINE_CMD_ALT_EXP':5,'DEFINE_COMMAND_EXP':4,
         'DEFINE_CMD_VER_EXP':7,'DEFINE_CMD_FULL':7,'DEFINE_CMD_ALT_COND':5,'DEFINE_CMD_COND':4,'DEFINE_CMD_ALT_COND_ANY':6}.get(mac, 3)
    head = 1 if mac in ('DEFINE_COMMAND','DEFINE_CMD','DEFINE_COMMAND_EXP','DEFINE_CMD_COND','DEFINE_CMD_VER_EXP') else 2
    if len(args) > n:   # join the description's extra pieces
        tail = n - head - 1
        args = args[:head] + [','.join(args[head:len(args) - tail])] + args[len(args) - tail:]
    if mac == 'DEFINE_CMD_VER_EXP':
        nm, al, ref, p, kind = k(args); defs[(nm + '_' + '_'.join(args[4:7]))] = (nm, al, ref, p, kind); continue
    if len(args) < n: continue
    nm, al, ref, p, kind = k(args)
    defs.setdefault(nm, (nm, al, ref, p, kind))
# CommandInfo literals: name, alias, opcode, description, ref, nparams, params, execute, parser
for m in re.finditer(r'CommandInfo\s+kCommandInfo_(\w+)\s*=\s*\{(.*?)\};', allsrc, re.S):
    f = [x.strip() for x in re.findall(r'"(?:[^"\\]|\\.)*"|[^,]+', m.group(2))]
    if len(f) < 9: continue
    unq = lambda x: x.strip().strip('"')
    parser = f[8]
    kind = 'expr' if 'Expression' in parser else ('default' if 'Default' in parser else 'custom:' + parser.strip())
    defs.setdefault(m.group(1), (unq(f[0]), unq(f[1]), f[4], f[6], kind))
# the order NVSE adds them (CommandTable.cpp)
ct = src[[f for f in src if f.endswith('/CommandTable.cpp')][0]]
L = ct.split('\n')
def body(name):
    i = next(k for k, l in enumerate(L) if l.startswith('void CommandTable::' + name + '()'))
    out = []; d = 0; st = False
    for l in L[i:]:
        d += l.count('{') - l.count('}'); st |= '{' in l; out.append(l)
        if st and d == 0: break
    return out
op = 0x1400; rows = []; miss = []
for fn in ['AddCommandsV1', 'AddCommandsV3s', 'AddCommandsV4', 'AddCommandsV5', 'AddCommandsV6']:
    for l in body(fn):
        s = l.split('//')[0].strip()
        m = re.match(r'ADD_CMD(_RET|_VER|_VER_RET)?\((\w+)(?:\s*,\s*([^)]*))?\)', s)
        c = re.match(r'ImportConsoleCommand\("(\w+)"', s)
        if c: rows.append((op, c.group(1), '', 0, 'console', [], 0)); op += 1; continue
        if not m: continue
        key = m.group(2); rest = [x.strip() for x in (m.group(3) or '').split(',')] if m.group(3) else []
        ret = {'kRetnType_Form': 1, 'kRetnType_String': 2, 'kRetnType_Array': 3}
        rt = 0
        if m.group(1) == '_RET': rt = ret.get(rest[0], 0)
        if m.group(1) in ('_VER', '_VER_RET'):
            if m.group(1) == '_VER_RET': rt = ret.get(rest[0], 0); v = rest[1:4]
            else: v = rest[0:3]
            key = key + '_' + '_'.join(v)
        d = defs.get(key) or defs.get(m.group(2))
        if not d: miss.append(key); rows.append((op, m.group(2), '', 0, 'unknown', [], rt)); op += 1; continue
        nm, al, ref, p, kind = d
        p = re.sub(r'std::size\((\w+)\)', r'\1', p)
        params = arrays.get(p, []) if kind != 'expr' else []
        if kind != 'expr' and p not in ('NULL', '0', 'nullptr') and p not in arrays: miss.append('params ' + p)
        rows.append((op, nm, al, 1 if ref in ('1', 'true') else 0, kind, params, rt)); op += 1
print('commands', len(rows), 'last', hex(op - 1), file=sys.stderr)
K = {'default': 0, 'expr': 1, 'console': 2}
out = ["// NVSE's script commands as scripts see them: opcode, name, alias, needs a reference, how its arguments are",
"// compiled (0 the game's own parser, 1 NVSE's expression parser, 2 a console command made a script command, 3 other),",
"// return type (0 number, 1 form, 2 string, 3 array) and parameter types (the game's kParamType values; 0x80 marks an",
"// optional one). Interface facts only, from xNVSE's command table (nvse_table.py); the opcodes are NVSE's own.",
"#define NVSE_NCMDS %d" % len(rows),
"static const struct { uint16_t op; const char *name, *alias; uint8_t ref, kind, ret, np; uint8_t p[26]; } nvse_cmds[] = {"]
for op, nm, al, ref, kind, params, rt in rows:
    # a plugin-name string through the game's own parser, as compiled scripts show (df 15 .. 01 00 <len> <text>)
    if nm in ('IsPluginInstalled', 'GetPluginVersion'): kind, params = 'default', [(0x00, False)]
    k = K.get(kind, 3)
    pl = [(t | (0x80 if o else 0)) for t, o in params if t is not None]
    if len(pl) != len(params): pl = []; k = 3 if k == 0 else k
    out.append('    {0x%04x, "%s", "%s", %d, %d, %d, %d, {%s}},' % (op, nm, al if re.match(r'^\w*$', al) else '', ref, k, rt, len(pl), ', '.join('0x%02x' % x for x in pl)))
out.append('};')
print('\n'.join(out))
