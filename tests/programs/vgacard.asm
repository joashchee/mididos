; our own test, of what programs look for in a VGA and a hard disk: the card's ROM, INT 10h AH=1Bh, the pause after a line, a copy by the latches
; with the odd/even bit set, and DOS's parameters of a disk. PART=1 to 5 does one of them; without it, all.
org 100h
%ifndef PART
%define PART 0
%endif
%macro same 3
 cmp %1,%2
 je %%ok
 mov al,%3
 jmp bad
%%ok:
%endmacro
%macro out2 3
 mov dx,%1
 mov ax,%2 | %3 << 8
 out dx,ax
%endmacro
%if PART=0 || PART=1
 mov ax,0c000h
 mov es,ax
 same word [es:0],0aa55h,1
 same word [es:1eh],'IB',2
 same byte [es:20h],'M',3
 xor bx,bx
 xor al,al
sum: add al,[es:bx]
 inc bx
 cmp bx,512
 jne sum
 same al,0,4
 push cs
 pop es
%endif
%if PART=0 || PART=2
 mov ax,10h
 int 10h
 mov ax,1b00h
 xor bx,bx
 mov di,block
 int 10h
 same al,1bh,10
 same byte [block+4],10h,11
 same byte [block+31h],3,12
 same byte [block+2ah],1,13
 les di,[block]
 same byte [es:di+2],0fh,14
 push cs
 pop es
%endif
%if PART=0 || PART=3
 mov dx,3dah                ; from the end of a picture's own pause, when it is on all the time
up: in al,dx
 test al,8
 jz up
down: in al,dx
 test al,8
 jnz down
 mov cx,64                  ; off and on in two reads in a row, from either place
wait1: in al,dx
 test al,1
 jnz next1
 in al,dx
 test al,1
 jnz got1
next1: loop wait1
 mov al,20
 jmp bad
got1: in al,dx              ; one on
 mov cx,64
wait2: in al,dx
 test al,1
 jnz next2
 in al,dx
 test al,1
 jnz got2
next2: loop wait2
 mov al,21
 jmp bad
got2:
%endif
%if PART=0 || PART=4
 mov ax,10h
 int 10h
 mov ax,0a000h
 mov es,ax
 mov bx,1                   ; a byte of its own in each plane, at 101h
 mov cl,11h
planes: mov dx,3c4h
 mov al,2
 mov ah,bl
 out dx,ax
 mov [es:101h],cl
 add cl,11h
 shl bl,1
 cmp bl,16
 jne planes
 out2 3c4h,2,15
 out2 3ceh,5,11h            ; the latched copy, with a bit for a mode the sequencer is not in
 mov al,[es:101h]
 mov [es:200h],al
 out2 3ceh,5,10h
 mov cl,11h
 xor bl,bl
back: mov dx,3ceh
 mov al,4
 mov ah,bl
 out dx,ax
 same [es:200h],cl,30
 add cl,11h
 inc bl
 cmp bl,4
 jne back
 push cs
 pop es
%endif
%if PART=0 || PART=5
 mov ax,440dh
 mov bx,3
 mov cx,860h
 mov dx,block
 int 21h
 mov al,40
 jc bad
 same byte [block+1],5,41
 same word [block+7],512,42
 mov ax,440dh
 mov bx,26
 mov cx,860h
 mov dx,block
 int 21h
 mov al,43
 jnc bad
%endif
 mov ax,3
 int 10h
 xor al,al
bad: push ax
 mov ax,3
 int 10h
 pop ax
 mov ah,4ch
 int 21h
block: times 64 db 0
