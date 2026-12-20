#!/usr/bin/env python3
"""RO31Compat for Archimedes' Box: three RISC OS 3.5 behaviours on RISC OS 3.1.

1. OS_ScreenMode (SWI &65).

RISC OS 3.5 added OS_ScreenMode for choosing a screen mode by its size and
colours instead of by number. Programs built with later C libraries (and
SDL ports) call it even when they only want an old mode, and on RISC OS
3.1 they stop with "SWI &65 not known". This module answers it there, from
the call's documented behaviour (the Programmer's Reference Manuals and
RISC OS Open's documentation), with no Acorn code:

  reason 0, select a mode: a mode number is set with VDU 22; a mode
            specifier (flags, width, height, log2 of bits per pixel) gets
            the RISC OS 3.1 mode nearest to it: 320x256, 640x256, 640x480
            or 640x512 in 2, 4, 16 or 256 colours
  reason 1, read the current mode: its number (OS_Byte 135)

Any other reason is left to RISC OS, which gives its usual error.

2. Wimp_Initialise with a newer version number. A desktop program that
says it was written for the RISC OS 3.5 window manager or later (version
350 and up) is refused by RISC OS 3.1 with "Bad version number passed to
Wimp_Initialise", even when it uses nothing newer. The module passes it on
as version 300 (RISC OS 3), as a user of the time would have patched it.

3. Wimp_ReadSysInfo 8, the desktop font. RISC OS 3.5 added reason 8,
which gives the font handle the desktop draws its text in, or 0 when it
uses the system font. RISC OS 3.1's desktop always uses the system font, so
the module answers 0; RISC OS 3.1 itself stops with "Bad parameter passed to
Wimp in R0" (Desdemona asks, through its DeskLib-style library, when it
opens its windows).

All three are also caught when they come through OS_CallASWI or
OS_CallASWIR12 (the way later C libraries make their calls once the
CallASWI module is loaded). RISC OS 3.1
sends unknown calls in its own range straight to "SWI not known" without
asking the unknown SWI vector, so the module looks at each SWI on its way
in, through the processor's SWI vector (the branch at address 8, put back
when the module is killed), and passes every other call straight on. It is
only loaded on RISC OS 3.1, which has no OS_ScreenMode of its own.

Needs the keystone assembler (pip install keystone-engine).

Licensed under GPL v2.0, see COPYING."""
import struct
from keystone import Ks, KS_ARCH_ARM, KS_MODE_ARM

CODE_AT = 0x100
SRC = """
init:
 stmfd sp!,{r0-r3,lr}
 mov r0,#8
 ldr r1,[r0]
 str r1,saved
 and r2,r1,#0x0f000000
 cmp r2,#0x0a000000
 bne ldrpc
 bic r2,r1,#0xff000000
 tst r2,#0x00800000
 orrne r2,r2,#0xff000000
 mov r2,r2,lsl #2
 add r2,r2,#16
 b gotorig
ldrpc:
 ldr r3,ldrpcpc
 bic r2,r1,#0xff000000
 bic r2,r2,#0x00f00000
 bic r2,r2,#0x000f0000
 bic r2,r2,#0x0000f000
 eor r1,r1,r2
 cmp r1,r3
 bne refuse
 add r2,r2,#16
 ldr r2,[r2]
gotorig:
 str r2,orig
 adr r1,swihandler
 sub r1,r1,#16
 mov r1,r1,lsr #2
 bic r1,r1,#0xff000000
 orr r1,r1,#0xea000000
 str r1,[r0]
 ldmfd sp!,{r0-r3,pc}
refuse:
 ldmfd sp!,{r0-r3,pc}
final:
 stmfd sp!,{r0-r1,lr}
 ldr r1,orig
 cmp r1,#0
 beq finaldone
 ldr r0,saved
 mov r1,#8
 str r0,[r1]
finaldone:
 ldmfd sp!,{r0-r1,pc}
swihandler:
 stmfd sp!,{r9,r10}
 bic r10,lr,#0xfc000003
 ldr r10,[r10,#-4]
 bic r10,r10,#0xff000000
 bic r10,r10,#0x20000
 cmp r10,#0x71
 moveq r10,r12
 cmp r10,#0x6f
 ldreq r10,[sp,#4]
 bic r10,r10,#0xff000000
 bic r10,r10,#0x20000
 ldr r9,readsysinfo
 cmp r10,r9
 bne notrsi
 cmp r0,#8
 bne notrsi
 mov r0,#0
 ldmfd sp!,{r9,r10}
 bics pc,lr,#0x10000000
notrsi:
 ldr r9,wimpinit
 cmp r10,r9
 bne notwimp
 cmp r0,#316
 movgt r0,#300
 ldmfd sp!,{r9,r10}
 ldr pc,orig
notwimp:
 cmp r10,#0x65
 movne r10,#2
 moveq r10,r0
 cmp r10,#1
 ldmfd sp!,{r9,r10}
 ldrhi pc,orig
 stmfd sp!,{r0-r3,lr}
 .word 0xe33ff003
 ldr r0,[sp]
 cmp r0,#1
 beq current
 cmp r1,#256
 bhs spec
domode:
 mov r2,r1
 mov r0,#22
 swi #0x20000
 mov r0,r2
 swi #0x20000
done:
 ldmfd sp!,{r0-r3,lr}
 bics pc,lr,#0x10000000
spec:
 ldr r2,[r1,#12]
 cmp r2,#3
 movhi r2,#3
 ldr r0,[r1,#4]
 ldr r3,[r1,#8]
 mov r1,#0
 cmp r0,#320
 bls pick
 mov r1,#4
 cmp r3,#256
 bls pick
 mov r1,#8
 cmp r3,#480
 bls pick
 mov r1,#12
pick:
 add r1,r1,r2
 adr r0,table
 ldrb r1,[r0,r1]
 b domode
current:
 mov r0,#135
 swi #0x20006
 str r2,[sp,#4]
 b done
ldrpcpc:
 .word 0xe59ff000
wimpinit:
 .word 0x400c0
readsysinfo:
 .word 0x400f2
saved:
 .word 0
orig:
 .word 0
table:
"""
# mode numbers by size (320x256, 640x256, 640x480, 640x512), then 1, 2, 4, 8 bits per pixel
MODES = bytes([4, 1, 9, 13, 0, 8, 12, 15, 25, 26, 27, 28, 18, 19, 20, 21])


def label(name):
    n = 0
    for line in SRC.split("\n"):
        line = line.strip()
        if line == name + ":":
            return CODE_AT + n * 4
        if line and not line.endswith(":"):
            n += 1
    raise KeyError(name)


def build():
    enc, _ = Ks(KS_ARCH_ARM, KS_MODE_ARM).asm(SRC, CODE_AT)
    code = bytes(enc) + MODES
    title = b"RO31Compat\0"
    helps = b"RO31Compat\t1.01 (20 Dec 2026) Archimedes' Box\0"
    head = struct.pack("<7I", 0, label("init"), label("final"), 0, 28, 28 + len(title), 0)
    body = head + title + helps
    assert len(body) <= CODE_AT
    return body + b"\0" * (CODE_AT - len(body)) + code


if __name__ == "__main__":
    open("RO31Compat,ffa", "wb").write(build())
