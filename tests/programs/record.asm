; records by the Sound Blaster: 16 bits at 44100 round a buffer with an interrupt each 4096, then 8 bits once by the time constant, then sample by sample.
; Writes D:\R16.RAW, D:\R8.RAW, D:\R1.RAW. Exit code 0, or the number of the check that failed.
org 100h
%macro dsp 1
 mov al,%1
 call write
%endmacro
%macro outb 2
 mov al,%2
 out %1,al
%endmacro
 mov dx,226h
 mov al,1
 out dx,al
 xor al,al
 out dx,al
 mov dx,22ah
 in al,dx
 cmp al,0aah
 mov cl,1
 jne near bad
 mov ax,250fh
 mov dx,irq
 int 21h
 in al,21h
 and al,7fh
 out 21h,al
 outb 0d4h,5                  ; DMA 5: 32768 words at 40000h, round and round
 outb 0d8h,0
 outb 0d6h,55h
 outb 0c4h,0
 outb 0c4h,0
 outb 8bh,4
 outb 0c6h,0ffh
 outb 0c6h,7fh
 outb 0d4h,1
 dsp 42h
 dsp 0ach
 dsp 44h
 dsp 0beh
 dsp 10h
 dsp 0ffh
 dsp 0fh
w1: hlt
 cmp word [n16],6
 jb w1
 dsp 0d5h
 cmp word [n8],0
 mov cl,2
 jne near bad
 mov dx,f16
 mov cx,49152
 call save
 outb 0ah,5                   ; DMA 1: 22222 bytes, once
 outb 0ch,0
 outb 0bh,45h
 outb 2,0
 outb 2,0
 outb 83h,4
 outb 3,0cdh
 outb 3,56h
 outb 0ah,1
 dsp 40h
 dsp 211
 dsp 24h
 dsp 0cdh
 dsp 56h
w2: hlt
 cmp word [n8],1
 jb w2
 in al,8                      ; the controller counted to its end
 test al,2
 mov cl,3
 jz bad
 mov dx,f8
 mov cx,22222
 call save
 mov di,buffer
 mov cx,2000
d: push cx
 dsp 20h
 mov dx,22eh
d1: in al,dx
 test al,80h
 jz d1
 mov dx,22ah
 in al,dx
 stosb
 pop cx
 test cx,127               ; from all over the wave
 jnz d2
 hlt
d2: loop d
 push cs
 pop ds
 mov ah,3ch
 xor cx,cx
 mov dx,f1
 int 21h
 mov bx,ax
 mov ah,40h
 mov cx,2000
 mov dx,buffer
 int 21h
 mov ah,3eh
 int 21h
 cmp word [other],0
 mov cl,4
 jne bad
 mov ax,4c00h
 int 21h
bad: mov al,cl
 mov ah,4ch
 int 21h
save: push cx                 ; cx bytes from 40000h to the file at dx
 mov ah,3ch
 xor cx,cx
 int 21h
 mov bx,ax
 pop cx
 push ds
 mov ax,4000h
 mov ds,ax
 xor dx,dx
 mov ah,40h
 int 21h
 pop ds
 mov ah,3eh
 int 21h
 ret
write: push dx
 push ax
 mov dx,22ch
wr: in al,dx
 test al,80h
 jnz wr
 pop ax
 out dx,al
 pop dx
 ret
irq: push ax
 push dx
 mov dx,224h
 mov al,82h
 out dx,al
 inc dx
 in al,dx
 and al,3
 cmp al,2
 je i16
 cmp al,1
 je i8
 inc word [cs:other]
 jmp short over_
i16: inc word [cs:n16]
 mov dx,22fh
 in al,dx
 jmp short over_
i8: inc word [cs:n8]
 mov dx,22eh
 in al,dx
over_: mov al,20h
 out 20h,al
 pop dx
 pop ax
 iret
n16 dw 0
n8 dw 0
other dw 0
f16 db 'D:\R16.RAW',0
f8 db 'D:\R8.RAW',0
f1 db 'D:\R1.RAW',0
buffer:
