; The MPU-401's intelligent mode and the Sound Blaster's MIDI port. While it runs, F0 7E 01 F7 90 3C 64 must come in at 1.5 s and again at 3 s. Exit code 0.
org 100h
 mov dx,331h
 mov al,0ffh
 call cmd
 mov al,0d0h                 ; a message for now, on track 0
 call cmd
 mov si,now_
 mov cx,2
 call put
 mov al,0e0h                 ; 240 beats a minute
 call cmd
 mov al,240
 mov dx,330h
 out dx,al
 mov al,0ech                 ; track 0 plays
 call cmd
 mov al,1
 mov dx,330h
 out dx,al
 mov al,0b8h
 call cmd
 mov al,0ah                  ; MIDI start, start playing
 call cmd
 mov si,events
play: call get               ; what it asks for
 cmp al,0fch
 je played
 cmp al,0f0h
 jne bad1
 lodsb
 mov cl,al
 xor ch,ch
 call put
 jmp play
played: mov al,97h            ; SysEx to the host
 call cmd
 mov di,buffer
 mov cx,5
take: call get
 stosb
 loop take
 mov si,buffer
 mov di,wanted
 mov cx,5
 repe cmpsb
 jne bad2
 mov al,0ffh                 ; and quiet
 call cmd
 mov dx,226h                 ; the Sound Blaster
 mov al,1
 out dx,al
 mov cx,2000
w1: loop w1
 xor al,al
 out dx,al
 mov cx,2000
w2: loop w2
 mov al,38h
 call dsp
 mov al,0c5h
 call dsp
 mov al,38h
 call dsp
 mov al,7
 call dsp
 mov al,34h                  ; UART mode, polled
 call dsp
 mov al,95h
 call dsp
 mov al,40h
 call dsp
 mov al,41h
 call dsp
 mov di,buffer
 mov cx,7
in_: mov dx,22eh
 in al,dx
 test al,80h
 jz in_
 mov dx,22ah
 in al,dx
 stosb
 loop in_
 mov si,buffer
 mov di,wanted2
 mov cx,7
 repe cmpsb
 jne bad3
 mov ax,4c00h
 int 21h
bad1: mov ax,4c01h
 int 21h
bad2: mov ax,4c02h
 int 21h
bad3: mov ax,4c03h
 int 21h
bad4: mov ax,4c04h
 int 21h
cmd: mov dx,331h             ; and its acknowledgement
 out dx,al
 call get
 cmp al,0feh
 jne bad4
 ret
get: mov dx,331h
g1: in al,dx
 test al,80h
 jnz g1
 dec dx
 in al,dx
 ret
put: mov dx,330h
p1: lodsb
 out dx,al
 loop p1
 ret
dsp: push ax
 mov dx,22ch
d1: in al,dx
 test al,80h
 jnz d1
 pop ax
 out dx,al
 ret
now_ db 0c1h,5
events db 4,0,91h,60,100, 3,24,60,0, 3,24,64,90, 1,0f8h, 4,10,91h,64,0, 2,0,0fch
wanted db 0ffh,0f0h,7eh,1,0f7h
wanted2 db 0f0h,7eh,1,0f7h,90h,3ch,64h
buffer times 16 db 0
