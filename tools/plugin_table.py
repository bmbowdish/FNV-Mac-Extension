# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Braden Bowdish
# An NVSE plugin DLL's command table from its load function: every registration call in order (placeholders too), so
# opcodes come out exact. Interface facts only (opcode, name, alias, needs-ref, return type, parameter types).
# usage: plugin_table.py plugin.dll   (finds "push <base>; ... call reg" then "push offset info; call reg" sequences)
import struct, sys, capstone
import os
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'dll_cmds.py')).read().split("text=[s for s in secs")[0])
text=[s for s in secs if s[0]=='.text'][0]
md=capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32); md.detail=True; md.skipdata=True
tb=base+text[1]; code=d[text[3]:text[3]+text[4]]
def raw_info(v):
    o=off(v)
    if o is None or o+40>len(d): return None
    ln,sn,opc,hp,ref,npar,par,ex=struct.unpack_from('<IIIIHHII',d,o)
    if npar>40 or (ln and off(ln) is None): return None
    ps=[]; po=off(par) if par else None
    for k in range(npar if po is not None else 0):
        t,opt=struct.unpack_from('<II',d,po+12*k+4); ps.append((t&0xff)|(0x80 if opt else 0))
    return (cstr(ln) or '', cstr(sn) or '', ref, ps)
# find the load function: the densest region of "push info; call reg"
L=list(md.disasm(code,tb))
X=capstone.x86
def imm(ins): return ins.operands[0].imm&0xffffffff if ins.id and ins.operands and ins.operands[0].type==X.X86_OP_IMM else None
def regcall(ins): return ins.id and ins.mnemonic=="call" and ins.operands[0].type==X.X86_OP_REG
out={}; op=None; pend=None; typ=0
i=0
if len(sys.argv)>3:   # plugin.dll base start-address: the registrations are in their own function
    op=int(sys.argv[2],16); i=next(k for k,x in enumerate(L) if x.address==int(sys.argv[3],16))
while i<len(L):
    ins=L[i]; v=imm(ins) if ins.mnemonic=='push' else None
    if v is not None and 0x1700<=v<0x8000:
        k=next((k for k in range(i+1,min(i+6,len(L))) if regcall(L[k])),None)
        if k is not None and any(L[m].mnemonic=='push' and imm(L[m]) is not None and raw_info(imm(L[m])) for m in range(k+1,min(k+4,len(L)))):
            op=v; pend=None; typ=0; i=k+1; continue
    if op is not None:
        if v is not None:
            if v<8 and L[i+1].mnemonic=='push': typ=v
            else: pend=raw_info(v)
        elif ins.id and ins.mnemonic=='call' and pend is not None:
            out[op]=pend+(typ,); op+=1; pend=None; typ=0
        elif ins.mnemonic=='ret' and len(out)>20: break
    i+=1
for o,(n,s,ref,ps,t) in sorted(out.items()): print('%04x\t%s\t%s\t%d\t%d\t%s'%(o,n,s,ref,t,' '.join('%02x'%p for p in ps)))
print(len(out),'registrations',sum(1 for v in out.values() if v[0]),'named',file=sys.stderr)
