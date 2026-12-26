; our own test, of what four old games rely on: names padded with spaces, the VESA modes' list out of the information block, the CGA's palettes,
; letters of a program's own in the picture modes. PART=1 to 4 does one of them; without it, all.
org 100h
%ifndef PART
%define PART 0
%endif
%macro same 3
 cmp %1,%2
 je %%ok
 mov ax,4c00h+%3
 int 21h
%%ok:
%endmacro
%macro colour 3             ; an attribute register, what it must hold
 mov ax,1007h
 mov bl,%1
 int 10h
 same bh,%2,%3
%endmacro
%if PART=0 || PART=1
 mov ah,3ch                 ; made as OLD.TXT, opened as "OLD     .TXT"
 xor cx,cx
 mov dx,plain
 int 21h
 mov al,1
 jc bad
 mov bx,ax
 mov ah,3eh
 int 21h
 mov ax,3d00h
 mov dx,padded
 int 21h
 mov al,2
 jc bad
 mov bx,ax
 mov ah,3eh
 int 21h
 mov ah,3ch                 ; and the other way
 xor cx,cx
 mov dx,padded2
 int 21h
 mov al,3
 jc bad
 mov bx,ax
 mov ah,3eh
 int 21h
 mov ax,3d00h
 mov dx,plain2
 int 21h
 mov al,4
 jc bad
 mov bx,ax
 mov ah,3eh
 int 21h
%endif
%if PART=0 || PART=2
 mov ax,4f00h
 mov di,block
 int 10h
 same ax,4fh,10
 lfs si,[block+14]
 xor bp,bp                  ; how many there are; 101h must be one
 xor dx,dx
modes:
 mov cx,[fs:si]
 cmp cx,0ffffh
 je listed
 inc bp
 cmp bp,64
 mov al,11
 ja bad
 cmp cx,101h
 jne other
 inc dx
other:
 mov ax,4f01h               ; into the same block
 mov di,block
 int 10h
 same ax,4fh,12
 add si,2
 jmp modes
listed:
 same dx,1,13
%endif
%if PART=0 || PART=3
 mov ax,4
 int 10h
 mov ax,0b00h               ; bright, on black
 mov bx,0010h
 int 10h
 mov ax,0b00h               ; green, red, brown
 mov bx,0100h
 int 10h
 colour 0,0,20
 colour 1,12h,21
 colour 2,14h,22
 colour 3,16h,23
 mov ax,0b00h               ; cyan, magenta, white
 mov bx,0101h
 int 10h
 colour 1,13h,24
 colour 2,15h,25
 colour 3,17h,26
 mov ax,0b00h               ; dark, on blue: the palette stays
 mov bx,0001h
 int 10h
 colour 0,1,27
 colour 1,3,28
 colour 3,7,29
%endif
%if PART=0 || PART=4
 mov ax,6
 int 10h
 mov ax,251fh               ; the letters from 128
 mov dx,own
 int 21h
 mov ax,0f000h              ; the usual letters
 mov fs,ax
 mov ax,0b800h
 mov es,ax
 mov ax,0980h
 mov bx,1
 mov cx,1
 int 10h
 same byte [es:0],0a5h,30
 same byte [es:2000h],5ah,31
 mov ax,0941h               ; those before are not touched by it
 mov bx,1
 mov cx,1
 int 10h
 mov al,[fs:0fa6eh+'A'*8+1]
 same [es:2000h],al,32
 mov ax,2543h               ; and the first 128
 mov dx,own-'A'*8
 int 21h
 mov ax,0941h
 mov bx,1
 mov cx,1
 int 10h
 same byte [es:0],0a5h,33
 mov ax,6                   ; a mode set anew has the usual ones again
 int 10h
 mov ax,0941h
 mov bx,1
 mov cx,1
 int 10h
 mov al,[fs:0fa6eh+'A'*8+1]
 same [es:2000h],al,34
%endif
 mov ax,3
 int 10h
 xor al,al
bad:
 mov ah,4ch
 int 21h
plain: db 'OLD.TXT',0
padded: db 'OLD     .TXT',0
plain2: db 'NEW.DAT',0
padded2: db 'NEW  .DAT',0
own: db 0a5h,5ah,0a5h,5ah,0a5h,5ah,0a5h,5ah
block: times 512 db 0
