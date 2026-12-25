; What a debugger does: loads DIVIDE.COM without starting it (4B01h), lets it run and end, makes a process of its own (55h) and ends that; both come back here.
; Started twice by a batch file: what it had is given back. Exit code 0.
org 100h
 mov sp,stack_
 mov ah,4ah
 mov bx,(stack_-$$+100h+15)/16
 int 21h
 jc near bad
 mov ax,cs
 mov [block+4],ax
 mov [block+8],ax
 mov [block+12],ax
 mov ax,4b01h
 mov dx,name
 mov bx,block
 int 21h
 jc near bad
 mov ah,62h
 int 21h
 mov es,bx
 mov word [es:0ah],back
 mov [es:0ch],cs
 mov ax,cs
 cmp [es:16h],ax
 jne near bad
 mov ds,bx
 mov es,bx
 cli
 mov ss,[cs:block+16]
 mov sp,[cs:block+14]
 sti
 pop ax
 jmp far [cs:block+18]
back: cli
 mov ax,cs
 mov ds,ax
 mov ss,ax
 mov sp,stack_
 sti
 mov ah,62h
 int 21h
 mov ax,cs
 cmp ax,bx
 jne bad
 mov ah,4dh
 int 21h
 or ax,ax
 jnz bad
 mov ah,48h                   ; a process in 4 KB of ours
 mov bx,100h
 int 21h
 jc bad
 mov dx,ax
 mov si,ax
 add si,100h
 mov ah,55h
 int 21h
 mov es,dx
 mov word [es:0ah],back2
 mov [es:0ch],cs
 mov ax,4c05h
 int 21h
back2: cli
 mov ax,cs
 mov ds,ax
 mov ss,ax
 mov sp,stack_
 sti
 mov ah,4dh
 int 21h
 cmp ax,5
 jne bad
 mov ax,4c00h
 int 21h
bad: mov ax,4c01h
 int 21h
name db 'DIVIDE.COM',0
block dw 0,tail,0,5ch,0,6ch,0,0,0,0,0
tail db 0,13
 align 16
 times 256 db 0
stack_:
