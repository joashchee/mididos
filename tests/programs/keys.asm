; a keyboard handler that reads port 60h and hands on: the BIOS must still get every key. Wants A, B, Enter typed. Exit code 0.
; With -DMOVED the hardware interrupts are at 50h, where a DOS extender may put them.
org 100h
%ifdef MOVED
%define NUMBER 51h
 cli
 push ds
 xor ax,ax
 mov ds,ax
 mov es,ax
 mov si,8*4
 mov di,50h*4
 mov cx,16
 cld
 rep movsw
 pop ds
 mov al,50h
 call move
 sti
%else
%define NUMBER 9
%endif
 mov ax,3500h+NUMBER
 int 21h
 mov [old],bx
 mov [old+2],es
 mov ax,2500h+NUMBER
 mov dx,mine
 int 21h
 mov si,want
next: xor ah,ah
 int 16h
 cmp al,[si]
 jne bad
 inc si
 cmp al,13
 jne next
 cmp word [count],5          ; three presses and two releases at least
 jb bad
 xor al,al
 jmp out_
bad: mov al,1
out_: push ax
 push ds
 lds dx,[old]
 mov ax,2500h+NUMBER
 int 21h
 pop ds
%ifdef MOVED
 cli
 mov al,8
 call move
 sti
%endif
 pop ax
 mov ah,4ch
 int 21h
%ifdef MOVED
move: mov ah,al                 ; the first eight hardware interrupts begin at AL
 in al,21h
 push ax
 mov al,11h
 out 20h,al
 mov al,ah
 out 21h,al
 mov al,4
 out 21h,al
 mov al,1
 out 21h,al
 pop ax
 out 21h,al
 ret
%endif
mine: push ax
 in al,60h
 inc word [cs:count]
 pop ax
 jmp far [cs:old]
old dd 0
count dw 0
want db 'ab',13
