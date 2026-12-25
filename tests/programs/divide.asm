; Turbo Pascal's timing divide (by 55, too large) goes on with FFFFh; any other divide error reaches the program's own handler. Exit code 0.
org 100h
 mov ax,2500h
 mov dx,mine
 int 21h
 mov cx,55
 mov dx,1000
 xor ax,ax
 div cx
 cmp ax,0ffffh
 jne bad
 cmp byte [hits],0
 jne bad
 mov cx,54
 mov dx,1000
 div cx
 cmp byte [hits],1
 jne bad
 mov ax,3500h
 int 21h
 cmp bx,mine
 jne bad
 mov ax,4c00h
 int 21h
bad: mov ax,4c01h
 int 21h
mine: inc byte [cs:hits]
 push bp
 mov bp,sp
 add word [bp+2],2            ; past the divide
 pop bp
 iret
hits db 0
