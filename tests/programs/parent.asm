; Starts DIVIDE.COM twice and goes on after it, its memory and registers as they were. Exit code 0.
org 100h
 mov sp,stack_
 mov ah,4ah
 mov bx,(stack_-$$+100h+15)/16
 int 21h
 jc bad
 mov ax,cs
 mov [block+4],ax
 mov [block+8],ax
 mov [block+12],ax
 mov cx,2
again: push cx
 mov ax,4b00h
 mov dx,name
 mov bx,block
 push cs
 pop es
 int 21h
 pop cx
 push cs
 pop ds
 jc bad
 mov ah,4dh
 int 21h
 or ax,ax
 jnz bad
 loop again
 mov ax,4c00h
 int 21h
bad: mov ax,4c01h
 int 21h
name db 'DIVIDE.COM',0
block dw 0,tail,0,5ch,0,6ch,0
tail db 0,13
 align 16
 times 256 db 0
stack_:
