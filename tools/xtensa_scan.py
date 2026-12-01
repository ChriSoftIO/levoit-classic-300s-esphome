#!/usr/bin/env python3
"""Scan an ESP32 Xtensa ELF for l32r literal references and map them to strings."""
import struct, re, sys, json, os

ELF = '/root/levoit/firmware_analysis/disassembly/ota_1_xtensa.elf'
FUNCS = '/root/levoit/firmware_analysis/reports/functions.txt'
STRINGS = '/root/levoit/firmware_analysis/reports/strings.txt'
OUT = '/root/levoit/firmware_analysis/reports/l32r_refs.tsv'
OUT2 = '/root/levoit/firmware_analysis/reports/func_names.tsv'

def load_segments(path):
    data = open(path,'rb').read()
    e_phoff = struct.unpack_from('<I', data, 0x1c)[0]
    e_phentsize = struct.unpack_from('<H', data, 0x2a)[0]
    e_phnum = struct.unpack_from('<H', data, 0x2c)[0]
    segs=[]
    for i in range(e_phnum):
        off = e_phoff + i*e_phentsize
        p_type, p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_flags, p_align = struct.unpack_from('<IIIIIIII', data, off)
        if p_type == 1:  # PT_LOAD
            segs.append((p_vaddr, data[p_offset:p_offset+p_filesz]))
    return segs

def seg_for(segs, va):
    for base, b in segs:
        if base <= va < base + len(b):
            return base, b
    return None, None

def read_u8(segs, va):
    base,b = seg_for(segs, va)
    if b is None: return None
    return b[va-base]

def decode_l32r(segs, pc):
    b0 = read_u8(segs, pc); b1 = read_u8(segs, pc+1); b2 = read_u8(segs, pc+2)
    if None in (b0,b1,b2): return None
    if (b0 & 0xf) != 1: return None
    imm = b1 | (b2<<8)
    if imm & 0x8000: imm -= 0x10000
    target = (((pc+3) & ~3) + (imm<<2)) & 0xffffffff
    return target

def parse_strings(path):
    d={}
    for line in open(path, errors='replace'):
        m=re.match(r'^([0-9a-fA-F]+)\s+(\S+)\s+(.*)$', line.rstrip('\n'))
        if m:
            d[int(m.group(1),16)] = (m.group(2), m.group(3))
    return d

def main():
    segs=load_segments(ELF)
    strings=parse_strings(STRINGS)
    funcs=[]
    for line in open(FUNCS):
        a,n,s,e=line.rstrip('\n').split('\t')
        funcs.append((int(a,16),n,int(s,16),int(e,16)))
    rows=[]
    name_rows=[]
    for entry,name,start,end in funcs:
        if not (0x40080000 <= entry < 0x4009e918 or 0x400d0020 <= entry < 0x401c7218):
            continue
        # linear decode within body
        pc=start
        lits=[]
        while pc <= end:
            b0=read_u8(segs,pc)
            if b0 is None: break
            ln = 2 if (b0 & 0xf) >= 8 else 3
            if ln==3:
                t=decode_l32r(segs,pc)
                if t is not None:
                    lits.append((pc,t))
            pc += ln
        # map literals to strings
        str_hits=[]
        for ip,t in lits:
            if t in strings:
                str_hits.append((ip,t,strings[t][1]))
        if str_hits:
            rows.append((entry,name,str_hits))
        # heuristic: function name string is often the first string literal that looks like an identifier
        cands=[h for h in str_hits if re.match(r'^[A-Za-z_][A-Za-z0-9_]{3,}$', h[2])]
        if cands:
            # prefer a string that appears in a log call; just take first
            name_rows.append((entry,name,cands[0][2],cands[0][1]))
    with open(OUT,'w') as f:
        for entry,name,hits in rows:
            for ip,t,s in hits:
                f.write(f'{entry:08x}\t{name}\t{ip:08x}\t{t:08x}\t{s}\n')
    with open(OUT2,'w') as f:
        for entry,name,newname,sa in name_rows:
            f.write(f'{entry:08x}\t{name}\t{newname}\t{sa:08x}\n')
    print('functions with string literals:',len(rows))
    print('functions with identifier-like first literal:',len(name_rows))
    print('total literal-string hits:',sum(len(h) for _,_,h in rows))
    # print matches for key strings
    keys=['humidifier_uart_','vesync_uart_','uart send','uart recv','Hardware version','humidifier_app_task','humidifier_device_init']
    for k in keys:
        print('---',k)
        n=0
        for entry,name,hits in rows:
            for ip,t,s in hits:
                if k in s:
                    print(f'{entry:08x} {name}  {ip:08x} -> {t:08x} {s}')
                    n+=1
                    if n>=15: break
            if n>=15: break

if __name__=='__main__':
    main()
