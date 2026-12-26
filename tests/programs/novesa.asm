; our own test: with -n the display card is a plain VGA. Without it the first check fails.
org 100h
%macro check 1
 je %%ok
 mov ax,4c00h+%1
 int 21h
%%ok:
%endmacro
 mov ax,4f00h            ; no answer: AL is not 4Fh, and nothing is written
 mov di,buffer
 int 10h
 cmp al,4fh
 setne al
 cmp al,1
 check 1
 cmp dword [buffer],'none'
 check 2
 mov ax,4f02h            ; no such mode: the text mode stays
 mov bx,101h
 int 10h
 cmp al,4fh
 setne al
 cmp al,1
 check 3
 mov ah,0fh
 int 10h
 cmp al,3
 check 4
 mov dx,1ceh             ; nor the ports of a larger card
 xor ax,ax
 out dx,ax
 inc dx
 in ax,dx
 cmp ax,0ffffh
 check 5
 mov ax,1a00h            ; a VGA all the same, with its 256 colours
 int 10h
 cmp al,1ah
 check 6
 mov ax,13h
 int 10h
 mov ah,0fh
 int 10h
 cmp al,13h
 check 7
 mov ax,4c00h
 int 21h
buffer: db 'none'
 times 512 db 0
