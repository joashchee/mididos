; our own test, of what music programs rely on. Exit code 0, else the number of the check. It ends with a text screen of 90 columns and 480 lines, which the picture must show whole.
org 100h
%macro cmos 1
 mov al,%1
 out 70h,al
 in al,71h
%endmacro
 cmos 18h                   ; 1: the memory above the first megabyte, as a PC's setup writes it down: more than 16 MB (Adlib Tracker II)
 mov ah,al
 cmos 17h
 mov bx,ax
 cmos 31h
 mov ah,al
 cmos 30h
 mov cl,1
 cmp ax,bx
 jne near bad
 cmp ax,4000h
 jb near bad
 mov ax,cs                  ; the page and offset of a buffer that lies in one 64 KB page
 mov dx,cs
 shl ax,4
 shr dx,12
 add ax,buffer
 adc dx,0
 mov [low_],ax
 mov [page_],dl
 mov dx,240h                ; the UltraSound, its interrupts off
 mov al,0bh
 out dx,al
 mov al,4ch
 xor ah,ah
 call gus
 mov al,4ch
 mov ah,1
 call gus
 mov si,16                  ; 16 bytes into its memory by hand: 100, 101...
fill: dec si
 mov ax,si
 call place
 add al,100
 mov dx,347h
 out dx,al
 or si,si
 jnz fill
 mov bl,45h                 ; 2: a copy from the card into memory (Inertia Player's scopes)
 mov cx,16
 call copy
 mov cl,2
 cmp byte [buffer],100
 jne near bad
 cmp byte [buffer+15],115
 jne near bad
 mov cl,3                   ; 3: which leaves the card's memory as it is
 mov ax,5
 call place
 mov dx,347h
 in al,dx
 cmp al,105
 jne near bad
 mov bl,45h                 ; 4: a copy takes its time: 8192 bytes some 12 ms, of which the timer sees 5 at least
 call count
 mov di,ax
 mov cx,8192
 call copy
 call count
 sub di,ax
 mov cl,4
 cmp di,1193*5
 jb bad
 mov ax,3                   ; the screen
 int 10h
 mov dx,3c2h
 mov al,0e7h
 out dx,al
 mov dx,3c4h
 mov ax,0101h
 out dx,ax
 mov dx,3d4h
 mov ax,0e11h
 out dx,ax
 mov si,crtc
 mov cx,(crtc_end-crtc)/2
next: lodsw
 out dx,ax
 loop next
 mov ax,4c00h
 int 21h
bad: mov al,cl
 mov ah,4ch
 int 21h
gus: mov dx,343h            ; register AL, its high byte AH
 out dx,al
 mov dx,345h
 mov al,ah
 out dx,al
 ret
place: push ax              ; the card's place AX, for port 347h
 mov dx,343h
 mov al,44h
 out dx,al
 mov dx,345h
 xor al,al
 out dx,al
 mov dx,343h
 mov al,43h
 out dx,al
 pop ax
 push ax
 mov dx,344h
 out dx,ax
 pop ax
 ret
copy: mov al,7              ; CX bytes from the card's start to the buffer by DMA 3, and wait for its end
 out 0ah,al
 out 0ch,al
 mov al,bl
 or al,3
 and al,0fbh
 or al,4
 out 0bh,al
 mov ax,[low_]
 out 6,al
 mov al,ah
 out 6,al
 mov al,[page_]
 out 82h,al
 mov ax,cx
 dec ax
 out 7,al
 mov al,ah
 out 7,al
 mov al,3
 out 0ah,al
 mov dx,343h
 mov al,42h
 out dx,al
 mov dx,344h
 xor ax,ax
 out dx,ax
 mov al,41h
 mov ah,23h
 call gus
wait_: mov dx,343h
 mov al,41h
 out dx,al
 mov dx,345h
 in al,dx
 test al,40h
 jz wait_
 ret
count: xor al,al            ; the timer's count
 out 43h,al
 in al,40h
 mov ah,al
 in al,40h
 xchg al,ah
 ret
crtc: db 0,6bh,1,59h,2,5ah,3,8eh,4,5fh,5,8ah,6,0bh,7,3eh,9,4fh,10h,0eah,11h,0ch,12h,0dfh,13h,2dh,15h,0e7h,16h,06h
crtc_end:
low_ dw 0
page_ db 0
align 16
buffer times 8192 db 0
