; our own test: DOS reads the whole of an EXE's last block of 512 bytes, though the header counts less of it (Scream Tracker 2 has what it needs there). Exit code 0.
org 0
 dw 'MZ',end_-start+32,1,0,2,10h,0ffffh,0,1000h,0,0,0,1ch,0,0,0
start: equ $
 mov ax,cs
 mov ds,ax
 xor al,al
 cmp word [cs:beyond-start],1234h
 je good
 mov al,1
good: mov ah,4ch
 int 21h
end_: equ $
beyond dw 1234h
 times 512-($-$$) db 0
