; our own test: a player that sets the timer anew at each tick keeps its tempo, however late a tick comes (Cubic Player with the UltraSound). 400 ticks of
; 5 ms are 2 s, by the time of day, which is not the timer's here. It works while it waits; with H it halts. Exit code 0; 1: too slow, 2: too quick.
org 100h
COUNT equ 5966
 mov al,[82h]
 mov [how],al
 mov ax,3508h
 int 21h
 mov [old],bx
 mov [old+2],es
 mov ax,2508h
 mov dx,tick
 int 21h
 call set
 mov cx,20
 call pass
 mov ah,2ch
 int 21h
 call hundredths
 mov [from],eax
 mov cx,400
 call pass
 mov ah,2ch
 int 21h
 call hundredths
 sub eax,[from]
 jns same_day
 add eax,8640000
same_day:
 push eax
 cli
 mov al,36h                 ; the timer as it was
 out 43h,al
 xor al,al
 out 40h,al
 out 40h,al
 lds dx,[old]
 mov ax,2508h
 int 21h
 sti
 pop eax
 mov bx,4c01h
 cmp eax,204
 ja done
 mov bl,2
 cmp eax,196
 jb done
 mov bl,0
done: mov ax,bx
 int 21h
pass:                       ; CX ticks
 mov [ticks],cx
again: cmp byte [how],'H'
 jne busy
 hlt
busy: cmp word [ticks],0
 jg again
 ret
tick: push ax
 dec word [cs:ticks]
 call set
 call set                   ; twice, as Cubic Player does
 mov al,20h
 out 20h,al
 pop ax
 iret
set: mov al,34h
 out 43h,al
 mov al,COUNT & 255
 out 40h,al
 mov al,COUNT >> 8
 out 40h,al
 ret
hundredths:                 ; of the day, in EAX
 movzx eax,ch
 imul eax,eax,60
 movzx ebx,cl
 add eax,ebx
 imul eax,eax,60
 movzx ebx,dh
 add eax,ebx
 imul eax,eax,100
 movzx ebx,dl
 add eax,ebx
 ret
how: db 0
ticks: dw 0
old: dd 0
from: dd 0
