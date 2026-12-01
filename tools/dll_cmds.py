# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Braden Bowdish
# Lists an NVSE plugin DLL's script commands: opcode (from the registration order in its load function), name, alias,
# needs-reference, parameter types. Interface facts only. usage: dll_cmds.py plugin.dll
import struct, sys, capstone
d=open(sys.argv[1],'rb').read()
pe=struct.unpack_from('<I',d,0x3c)[0]; ns=struct.unpack_from('<H',d,pe+6)[0]; so=struct.unpack_from('<H',d,pe+20)[0]
base=struct.unpack_from('<I',d,pe+24+28)[0]; secs=[]
for i in range(ns):
    o=pe+24+so+40*i; nm=d[o:o+8].rstrip(b'\0').decode(); vs,va,rs,ra=struct.unpack_from('<IIII',d,o+8); secs.append((nm,va,max(vs,rs),ra,rs))
def off(v):
    r=v-base
    for nm,va,vs,ra,rs in secs:
        if va<=r<va+rs: return r-va+ra
def cstr(v):
    o=off(v) if v else None
    if o is None: return None
    e=d.find(b'\0',o)
    if e<0 or e-o>120: return None
    s=d[o:e]
    return s.decode('ascii') if all(32<=c<127 for c in s) else None
def info(v):
    o=off(v)
    if o is None or o+40>len(d): return None
    ln,sn,opc,hp,ref,npar,par,ex,pa,ev,fl=struct.unpack_from('<IIIIHHIIIII',d,o)
    name=cstr(ln)
    if not name or not name.replace('_','').isalnum() or npar>40 or off(ex) is None: return None
    ps=[]
    po=off(par) if par else None
    for k in range(npar if po is not None else 0):
        t,opt=struct.unpack_from('<II',d,po+12*k+4); ps.append((t&0xff)|(0x80 if opt else 0))
    return name,cstr(sn) or '',ref,ps
text=[s for s in secs if s[0]=='.text'][0]
md=capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32); md.skipdata=True
code=d[text[3]:text[3]+text[4]]; seq=[]; cur=None; last_push=None
ins_list=list(md.disasm(code,base+text[1]))
# registration: "push offset CommandInfo" followed within a few instructions by a call; opcode base: "push imm (0x2000..0x7fff)" then call
out=[]; opcode=None
for i,ins in enumerate(ins_list):
    if ins.mnemonic=='push' and ins.op_str.startswith('0x'):
        v=int(ins.op_str,16)
        if 0x1700<=v<0x8000 and i+1<len(ins_list) and ins_list[i+1].mnemonic in('call','mov') :
            # candidate SetOpcodeBase
            nxt=[x.mnemonic for x in ins_list[i+1:i+4]]
            if 'call' in nxt: cand=v
            else: cand=None
            if cand is not None: out.append(('base',cand,ins.address))
        else:
            inf=info(v)
            if inf: out.append(('cmd',inf,ins.address))
# keep the longest run: bases followed by commands
res=[]; opcode=None
for k in out:
    if k[0]=='base': opcode=k[1]
    elif opcode is not None: res.append((opcode,)+k[1]); opcode+=1
for op,name,sn,ref,ps in res: print('%04x\t%s\t%s\t%d\t%s'%(op,name,sn,ref,' '.join('%02x'%p for p in ps)))
print(len(res),'commands', 'bases',[hex(k[1]) for k in out if k[0]=='base'],file=sys.stderr)
