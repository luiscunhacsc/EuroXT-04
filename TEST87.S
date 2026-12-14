.intel_syntax noprefix
.code16
.text
int 0x11
test al,2
jz absent
fninit
fild word ptr [six+256]
fild word ptr [seven+256]
fmulp
fistp word ptr [answer+256]
fwait
cmp word ptr [answer+256],42
jne fail
fld dword ptr [square+256]
fsqrt
fistp word ptr [answer+256]
fwait
cmp word ptr [answer+256],9
jne fail
mov dx,offset good+256
jmp print
absent:
mov dx,offset missing+256
jmp print
fail:
mov dx,offset bad+256
print:
mov ah,9
int 0x21
mov ax,0x4c00
int 0x21
six: .word 6
seven: .word 7
square: .float 81.0
answer: .word 0
good: .ascii "8087 OK   6 x 7 = 42   SQRT(81) = 9\r\n$"
bad: .ascii "8087 arithmetic error\r\n$"
missing: .ascii "8087 absent\r\n$"
