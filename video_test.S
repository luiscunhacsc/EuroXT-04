/* Floppy video probe: BIOS color mode 4 or direct Hercules mode. */
.intel_syntax noprefix
.code16
.section .text
 cli
 xor ax,ax
 mov ss,ax
 mov sp,0x7c00
 mov ds,ax
 sti
 mov al,[0x0449]
 cmp al,7
 je mono
 mov ax,4
 int 0x10
 mov ax,0xb800
 mov es,ax
 xor di,di
 mov ax,0x1b1b
 mov cx,8192
 cld
 rep stosw
 jmp end
 mono:
 mov dx,0x3bf
 mov al,3
 out dx,al
 mov dx,0x3b8
 mov al,0x0a
 out dx,al
 mov ax,0xb000
 mov es,ax
 xor di,di
 mov ax,0xa5a5
 mov cx,16384
 cld
 rep stosw
 end:
 jmp end
 .org 510
 .word 0xaa55
