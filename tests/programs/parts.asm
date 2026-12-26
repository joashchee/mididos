; What engine/bench.c runs to time one kind of work at a time: a fixed amount, then it ends. The argument is the part, 1 to 6.
org 100h
 cld
 mov bl,[82h]
 sub bl,'1'
 cmp bl,6
 jae wrong
 xor bh,bh
 shl bx,1
 call [parts+bx]
 mov ax,3
 int 10h
 mov ax,4c00h
 int 21h
wrong: mov ax,4c01h
 int 21h
parts dw words_,copies,fpu,planes,ports,calls

words_: mov bp,240              ; 1: 16-bit code as an old compiler makes it: a sieve
.again: mov di,buffer
 mov cx,4096
 mov ax,101h
 rep stosw
 mov si,2
.next: cmp byte [buffer+si],0
 je .no
 mov di,si
 add di,si
.strike: cmp di,8192
 jae .no
 mov byte [buffer+di],0
 add di,si
 jmp .strike
.no: inc si
 cmp si,8192
 jb .next
 dec bp
 jnz .again
 ret

copies: mov dx,60000            ; 2: 32 KB at a time, in memory
 mov ax,cs
 add ax,1000h
 mov ds,ax
 mov es,ax
.again: xor si,si
 mov di,8000h
 mov cx,2000h
 rep movsd
 dec dx
 jnz .again
 push cs
 pop ds
 ret

fpu: mov ecx,800000             ; 3: the maths processor: a point turned round and round
 fninit
 fld1
 fldz
.again: fld st1
 fmul dword [cosine]
 fld st1
 fmul dword [sine]
 fsubp st1,st0
 fld st2
 fmul dword [sine]
 fld st2
 fmul dword [cosine]
 faddp st1,st0
 fstp st2
 fstp st2
 dec ecx
 jnz .again
 fninit
 ret
cosine dd 0.99995
sine dd 0.0099998

planes: mov ax,12h              ; 4: 640 by 480 in 16 colours, plane by plane
 int 10h
 mov ax,0a000h
 mov es,ax
 mov dx,3c4h
 mov bp,96
.again: mov ax,bp
 and al,15
 mov ah,al
 mov al,2
 out dx,ax
 xor di,di
 mov cx,38400
.byte: mov al,[es:di]
 xor al,cl
 stosb
 loop .byte
 dec bp
 jnz .again
 ret

ports: mov dx,3dah              ; 5: ports asked, as programs do that wait for the screen
 mov ecx,1000000
.again: in al,dx
 dec ecx
 jnz .again
 ret

calls: mov bp,60000            ; 6: calls of DOS and the BIOS
.again:
%rep 4
 mov ah,30h
 int 21h
 mov ah,0fh
 int 10h
%endrep
 dec bp
 jnz .again
 ret
buffer:
