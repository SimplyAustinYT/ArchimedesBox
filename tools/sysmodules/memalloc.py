#!/usr/bin/env python3
"""Builds MemAlloc for Archimedes' Box: a small RISC OS module with the star
commands many games of the time call from their !Run files to make room
(*ScreenSize 160K, *SpriteSize 32K Error ..., *RMASize 0...).

Written for Archimedes' Box from the commands' documented behaviour (their
names and what they set, as RISC OS Open's wiki lists them, and the RISC OS
calls they need from the Programmer's Reference Manuals): no Acorn code was
looked at or used. Each command takes a size in Kbytes (an optional K
after it) and, after that, an optional command to run if the change can't
be made (games put "Error <message>" there).

  *FontFree, *RMAFree, *SpriteFree  make at least that much free space
  *FontSize, *RAMFSSize, *RMASize, *ScreenSize, *SpriteSize, *SystemSize
                                    set the area to that size

Needs the keystone assembler (pip install keystone-engine). Writes
MemAlloc,ffa and, with --zip, system/Archimedes-Box-System-modules.zip
(it and RO31Compat, from ro31compat.py, in !System.310.Modules, with
their RISC OS file type), which
Archimedes' Box adds to its !System on first start.

An area that can't shrink all the way (*RMASize 0 while modules are in
it) shrinks as far as it can without an error, unless a command to run
instead was given: games of the time ask for 0 to free what they can
(YAIG's !Run stopped with "Unable to move memory").

Licensed under GPL v2.0, see COPYING."""
import sys, zipfile, time
import struct
from keystone import *
cmds=[("FontFree",4,1),("FontSize",4,0),("RAMFSSize",5,0),("RMAFree",1,1),("RMASize",1,0),
      ("ScreenSize",2,0),("SpriteFree",3,1),("SpriteSize",3,0),("SystemSize",0,0)]
stubs="\n".join("cmd_%s:\n stmfd sp!,{r7-r11,lr}\n mov r7,#%d\n mov r8,#%d\n b common"%(n,a,m) for n,a,m in cmds)
src="""
common:
 mov r1,r0
skip1: ldrb r2,[r1]
 cmp r2,#32
 addeq r1,r1,#1
 beq skip1
 mov r3,#0
digit: ldrb r2,[r1]
 sub r2,r2,#48
 cmp r2,#9
 bhi nodig
 mov r4,r3,lsl #3
 add r3,r4,r3,lsl #1
 add r3,r3,r2
 add r1,r1,#1
 b digit
nodig: ldrb r2,[r1]
 cmp r2,#75
 cmpne r2,#107
 addeq r1,r1,#1
 mov r9,r3,lsl #10
skip2: ldrb r2,[r1]
 cmp r2,#32
 addeq r1,r1,#1
 beq skip2
 mov r10,r1
 cmp r8,#0
 bne free
 mov r0,r7
 swi #0x2005c
 bvs fail
 mov r5,r1
 b change
free:
 cmp r7,#1
 bne free3
 mov r0,#5
 swi #0x2001e
 movvs r3,#0
 mov r5,r3
 b change
free3:
 cmp r7,#3
 bne free4
 mov r0,#3
 swi #0x2005c
 bvs fail
 movs r5,r1
 beq change
 ldr r2,[r0]
 ldr r3,[r0,#12]
 sub r5,r2,r3
 b change
free4:
 swi #0x60080
 movvs r5,#0
 subvc r5,r3,r2
change:
 subs r1,r9,r5
 beq ok
 cmp r8,#0
 bne grow
 b doit
grow:
 ble ok
doit:
 mov r4,r1
 mov r0,r7
 swi #0x2002a
 bvc ok
 cmp r4,#0
 bge fail
 ldrb r2,[r10]
 cmp r2,#32
 bls ok
fail:
 mov r11,r0
 ldrb r2,[r10]
 cmp r2,#32
 bls bad
 mov r0,r10
 swi #0x20005
 bvs bad2
ok:
 ldmfd sp!,{r7-r11,lr}
 bics pc,lr,#0x10000000
bad:
 mov r0,r11
bad2:
 ldmfd sp!,{r7-r11,lr}
 orrs pc,lr,#0x10000000
"""
ks=Ks(KS_ARCH_ARM,KS_MODE_ARM)
code_src=stubs+"\n"+src
# layout: header (7 words) | title | help | command table | code
title=b"MemAlloc\0"
helps=b"MemAlloc\t1.00 (19 Dec 2026) Archimedes' Box\0"
def al(b): return b+b"\0"*((-len(b))%4)
hdr_len=7*4
title_off=hdr_len; help_off=title_off+len(title)
table_off=help_off+len(helps); table_off+=(-table_off)%4

# need code offsets: build table after knowing code start; table size fixed
table_entries=[]
size=0
for n,a,m in cmds:
    nb=al(n.encode()+b"\0"); size+=len(nb)+16
synhelp=[("Syntax: *%s <size>[K] [<command to run if it can't be done>]\0"%n).encode() for n,a,m in cmds]
blurb={"FontFree":"sets the free space in the font cache","FontSize":"sets the font cache size","RAMFSSize":"sets the RAM disc size",
"RMAFree":"sets the free space in the module area","RMASize":"sets the module area size","ScreenSize":"sets the screen memory size",
"SpriteFree":"sets the free space in the system sprite area","SpriteSize":"sets the system sprite area size","SystemSize":"sets the system heap size"}
cmdhelp=[("*%s %s, in Kbytes.\r%s"%(n,blurb[n],s.decode()[:-1])).encode()+b"\0" for (n,a,m),s in zip(cmds,synhelp)]
strings_off=table_off+size+1
strs=b""; so=[];ho=[]
for s,h in zip(synhelp,cmdhelp):
    so.append(strings_off+len(strs)); strs+=s
    ho.append(strings_off+len(strs)); strs+=h
code_off=strings_off+len(strs); code_off+=(-code_off)%4
enc,_=ks.asm(code_src,code_off)
# find stub addresses: assemble each prefix
addr={n:code_off+16*i for i,(n,a_,m) in enumerate(cmds)}
tab=b""
for i,(n,a,m) in enumerate(cmds):
    tab+=al(n.encode()+b"\0")+struct.pack("<4I",addr[n],1|(255<<16),so[i],ho[i])
tab+=b"\0"
assert len(tab)==size+1
body=title+helps+b'\0'*(table_off-help_off-len(helps))+tab+strs
body+=b"\0"*(code_off-hdr_len-len(body))
hdr=struct.pack("<7I",0,0,0,0,title_off,help_off,table_off)
mod=hdr+body+bytes(enc)
if "--zip" in sys.argv:
    import os
    out=os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)),"..","..","system","Archimedes-Box-System-modules.zip"))
    zi=zipfile.ZipInfo("!System/310/Modules/MemAlloc",date_time=(2026,12,19,12,0,0))
    zi.create_system=13
    zi.external_attr=0x81800000|0x33
    # Acorn extra field: "ARC0", load address (file type FFA, module), exec address, attributes (read/write)
    zi.extra=struct.pack("<HH4sIIII",0x4341,20,b"ARC0",0xFFFFFA00,0,3,0)
    sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
    import ro31compat
    zs=zipfile.ZipInfo("!System/310/Modules/RO31Compat",date_time=(2026,12,19,12,0,0))
    zs.create_system=13
    zs.external_attr=0x81800000|0x33
    zs.extra=struct.pack("<HH4sIIII",0x4341,20,b"ARC0",0xFFFFFA00,0,3,0)
    with zipfile.ZipFile(out,"w",zipfile.ZIP_DEFLATED) as z:
        z.writestr(zi,mod)
        z.writestr(zs,ro31compat.build())
    print("wrote",out)
else:
    open("MemAlloc,ffa","wb").write(mod)
print(len(mod),"bytes")
