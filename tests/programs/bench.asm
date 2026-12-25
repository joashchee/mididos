; What engine/bench.c runs to time the processor: sixteen voices mixed, as music programs do it, for ever.
org 100h
 mov ax,cs
 add ax,1000h                    ; 64 KB of its own for the samples
 mov fs,ax
 xor bx,bx
fill: mov [fs:bx],bl
 inc bx
 jnz fill
again: mov bp,voices
voice: mov edx,[bp]              ; the place, 16 bits of fraction
 mov esi,[bp+4]                  ; the step
 movsx ecx,word [bp+8]           ; the volume
 mov di,mix
one: mov ebx,edx
 shr ebx,16
 movsx eax,byte [fs:bx]
 imul eax,ecx
 sar eax,4
 add [di],eax
 add edx,esi
 add di,4
 cmp di,mix+1024
 jb one
 mov [bp],edx
 add bp,12
 cmp bp,voices+16*12
 jb voice
 mov di,mix                      ; and the mix cut to 16 bits
clip: mov eax,[di]
 cmp eax,32767
 jle low_
 mov eax,32767
low_: cmp eax,-32768
 jge good
 mov eax,-32768
good: mov [di+1024],ax
 xor eax,eax
 mov [di],eax
 add di,4
 cmp di,mix+1024
 jb clip
 jmp again
voices:
%assign v 0
%rep 16
 dd v*1234567, 40000+v*9973, 40+v*5
%assign v v+1
%endrep
align 4
mix:
