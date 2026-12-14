/* Original loader for the emulated 615/4/17 HD20. C0,H1,S1 is LBA 17. */
.intel_syntax noprefix
.code16
.section .text
 cli
 xor ax,ax
 mov ss,ax
 mov sp,0x7c00
 mov ds,ax
 mov es,ax
 sti
 mov si,0x7c00
 mov di,0x0600
 mov cx,256
 cld
 rep movsw
 ljmp 0, boot+0x0600
 boot:
 mov ax,0x0201
 mov bx,0x7c00
 mov cx,1
 mov dh,1
 int 0x13
 jc error
 cmp word ptr [0x7dfe],0xaa55
 jne error
 ljmp 0, 0x7c00
 error:
 mov ax,0x0e45
 mov bx,7
 int 0x10
 cli
 halt: hlt
 jmp halt
 .org 446
