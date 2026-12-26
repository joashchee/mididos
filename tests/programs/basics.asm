; our own test: prints, files, a search, memory, the clock's tick, the Adlib's timer, the arguments. Exit code 0 when all is right.
org 100h
%macro check 1
 jc %%bad
 jmp %%ok
%%bad: mov al,%1
 mov ah,4ch
 int 21h
%%ok:
%endmacro
; loaded above the first 64 KB, where some packed programs unpack wrongly (LZEXE's: packed.asm); and free interrupts look free, for DOS extenders
 mov ax,cs
 cmp ax,0ff0h
 jb bad14
 xor ax,ax
 mov es,ax
 mov eax,[es:78h*4]
 or eax,[es:60h*4]
 jnz bad15
 push cs
 pop es
 mov ah,4ah              ; give back what is not used
 mov bx,1000h
 int 21h
 check 1
 mov ah,48h
 mov bx,100h
 int 21h
 check 2
 mov es,ax
 mov ah,49h
 int 21h
 check 3
 mov ah,3ch              ; write a file, on D:
 xor cx,cx
 mov dx,name
 int 21h
 check 4
 mov bx,ax
 mov ah,40h
 mov cx,5
 mov dx,text
 int 21h
 check 5
 mov ax,4200h
 xor cx,cx
 mov dx,1
 int 21h
 check 6
 mov ah,3fh
 mov cx,100
 mov dx,buffer
 int 21h
 check 7
 cmp ax,4
 jne bad8
 cmp word [buffer],'el'
 jne bad8
 mov ah,3eh
 int 21h
 check 9
 mov ah,4eh              ; and find it
 xor cx,cx
 mov dx,wild
 int 21h
 check 10
 cmp word [80h+30],'TE'
 jne bad8
 mov ax,3d00h            ; nothing above the drive's folder
 mov dx,above
 int 21h
 jnc bad11
 xor ax,ax               ; the tick
 mov es,ax
 mov bx,[es:46ch]
 mov cx,0
wait_: hlt
 cmp bx,[es:46ch]
 loope wait_
 je bad12
 mov dx,388h             ; the Adlib's timer 1, as programs look for the card
 mov ax,6004h
 call opl
 mov ax,8004h
 call opl
 in al,dx
 test al,0e0h
 jnz bad13
 mov ax,0ff02h
 call opl
 mov ax,2104h
 call opl
 mov cx,2000
spin: in al,dx
 loop spin
 and al,0e0h
 cmp al,0c0h
 jne bad13
 mov ah,9
 mov dx,done
 int 21h
 mov ax,4c00h
 int 21h
opl: out dx,al
 mov al,ah
 inc dx
 out dx,al
 dec dx
 ret
bad8: mov ax,4c08h
 int 21h
bad11: mov ax,4c0bh
 int 21h
bad12: mov ax,4c0ch
 int 21h
bad13: mov ax,4c0dh
 int 21h
bad14: mov ax,4c0eh
 int 21h
bad15: mov ax,4c0fh
 int 21h
name db 'D:\TEST.TXT',0
wild db 'D:\TE*.*',0
above db 'D:\..\..\..\ETC\PASSWD',0
text db 'hello'
done db 'all right',13,10,'$'
buffer times 100 db 0
