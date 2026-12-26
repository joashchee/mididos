; our own test: 800 by 600, lines longer than what is seen, the video state kept and put back, the letters where every PC has them
org 100h
%macro same 3
 cmp %1,%2
 je %%ok
 mov ax,4c00h+%3
 int 21h
%%ok:
%endmacro
 mov ax,0f000h
 mov es,ax
 mov eax,[es:0fa6eh+'1'*8]
 or eax,[es:0fa6eh+'1'*8+4]
 jnz letters
 mov ax,4c02h
 int 21h
letters:
 push cs
 pop es
 mov ax,4f01h
 mov cx,103h
 mov di,buffer
 int 10h
 same ax,4fh,3
 same word [buffer+18],800,4
 same word [buffer+20],600,5
 mov ax,4f02h
 mov bx,103h
 int 10h
 same ax,4fh,6
 mov ax,4f06h            ; 1024 dots a line
 xor bx,bx
 mov cx,1024
 int 10h
 same ax,4fh,7
 same bx,1024,8
 same cx,1024,9
 same dx,2048,10
 mov ax,4f06h            ; more than there is memory for: refused, and nothing changed
 xor bx,bx
 mov cx,8000
 int 10h
 same ax,24fh,11
 mov ax,4f06h
 mov bx,1
 int 10h
 same cx,1024,12
 mov ax,1010h            ; a colour of our own
 mov bx,77
 mov dh,11
 mov cx,2233h & 3f3fh
 int 10h
 mov ax,4f04h
 mov dx,0
 mov cx,15
 int 10h
 same ax,4fh,13
 same bx,14,14
 mov ax,4f04h
 mov dx,1
 mov cx,15
 mov bx,buffer
 int 10h
 same ax,4fh,15
 mov ax,3
 int 10h
 mov ax,4f04h
 mov dx,2
 mov cx,15
 mov bx,buffer
 int 10h
 same ax,4fh,16
 mov ax,4f03h
 int 10h
 same bx,103h,17
 mov ax,4f06h
 mov bx,1
 int 10h
 same cx,1024,18
 mov ax,1015h
 mov bx,77
 int 10h
 same dh,11,19
 same cx,2233h & 3f3fh,20
 mov ax,0a000h           ; line 1 begins at 1024: a line of dots there is the picture's second line
 mov es,ax
 mov ax,4f05h
 xor bx,bx
 xor dx,dx
 int 10h
 mov ax,1010h
 mov bx,5
 mov dh,63
 mov cx,3f3fh
 int 10h
 mov di,1024
 mov cx,800
 mov al,5
 rep stosb
 mov ah,86h
 xor cx,cx
 mov dx,20000
 int 15h
 mov ax,4c00h
 int 21h
buffer: times 1024 db 0
