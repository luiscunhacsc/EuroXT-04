.intel_syntax noprefix
.code16
.text
xor ax,ax
mov ds,ax
mov ss,ax
mov sp,0x7c00
fninit
fild word ptr [six+0x7c00]
fild word ptr [seven+0x7c00]
fmulp
fistp word ptr [0x500]
lea si,[msg+0x7c00]
again:
lodsb
test al,al
jz result
mov ah,14
int 0x10
jmp again
result:
mov ax,[0x500]
xor dx,dx
mov bx,10
div bx
add al,48
mov ah,14
int 0x10
mov ax,dx
add al,48
mov ah,14
int 0x10
hlt
six: .word 6
seven: .word 7
msg: .asciz "EURO XT   /   Intel 8087\r\n\r\nFILD  6\r\nFILD  7\r\nFMULP\r\nFISTP [0500h]\r\n\r\n6 x 7 = "
.org 510
.word 0xaa55
