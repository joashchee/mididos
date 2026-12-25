; says what is typed to it, by the line call once and then by the key call, until Ctrl-Z
org 100h
 mov ah,0ah
 mov dx,line
 int 21h
 mov dl,'<'
 mov ah,2
 int 21h
again: mov ah,0bh
 int 21h
 or al,al
 jz done
 mov ah,8
 int 21h
 cmp al,26
 je done
 cmp al,' '
 jb again
 mov dl,al
 mov ah,2
 int 21h
 jmp again
done: mov ah,9
 mov dx,last
 int 21h
 mov ax,4c00h
 int 21h
last db '>',13,10,'$'
line db 80,0
