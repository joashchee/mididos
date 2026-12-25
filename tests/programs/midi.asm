; MIDI out through the MPU-401: UART mode, then a chord, held for half a second. Exit code 0 when the port answered.
org 100h
 mov dx,331h
 mov al,3fh
 out dx,al
 mov cx,0
ack: in al,dx
 test al,80h
 jz got
 loop ack
 mov ax,4c01h
 int 21h
got: mov dx,330h
 in al,dx
 cmp al,0feh
 mov ax,4c02h
 jne out_
 mov si,notes
 mov cx,8
send: lodsb
 out dx,al
 loop send
 xor ax,ax
 mov es,ax
 mov bx,[es:46ch]
 add bx,27
wait_: hlt
 cmp bx,[es:46ch]
 jne wait_
 mov ax,4c00h
out_: int 21h
notes db 0c0h,0,90h,60,100,64,100,0f8h          ; the second note by running status, and a clock byte
