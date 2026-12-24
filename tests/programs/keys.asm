; a keyboard handler that reads port 60h and hands on: the BIOS must still get every key. Wants A, B, Enter typed. Exit code 0.
org 100h
 mov ax,3509h
 int 21h
 mov [old],bx
 mov [old+2],es
 mov ax,2509h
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
 lds dx,[old]
 mov ax,2509h
 int 21h
 pop ax
 mov ah,4ch
 int 21h
mine: push ax
 in al,60h
 inc word [cs:count]
 pop ax
 jmp far [cs:old]
old dd 0
count dw 0
want db 'ab',13
