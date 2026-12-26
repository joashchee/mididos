; our own test: a program that asks for an exact amount of memory is loaded low, and has the 600,000 bytes some count for themselves; with -DPKLITE
; it looks packed by PKLITE, and must be above the first 64 KB. Exit code 0 when it is so.
org 0
 db 'MZ'
 dw (end-start+32) % 512, (end-start+32+511) / 512, 0, 2, 256, 256, 0, 256, 0, 0, 0, 1ch, 0
%ifdef PKLITE
 db 'PKLI'
start:
 db 'TE'                 ; as code: push sp, inc bp
 mov ax,cs
 cmp ax,1000h
%else
 dd 0
start:
 mov ah,48h
 mov bx,0ffffh
 int 21h                 ; BX: the most there is
 mov ax,[2]              ; DS is the PSP
 mov cx,ds
 sub ax,cx
 add ax,bx
 cmp ax,600000/16
%endif
 mov ax,4c00h
 jae good
 mov al,1
good:
 int 21h
end: times 700 db 0
