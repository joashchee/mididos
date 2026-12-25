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
 mov cx,end_-notes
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
; the second note by running status; a clock byte inside a note and inside a SysEx; a SysEx cut short; two data bytes that belong to nothing
notes db 0c0h,0,90h,60,100,64,0f8h,100,0f0h,7eh,0f8h,7fh,0f7h,1,2,0f0h,7eh,0f1h,5,0e0h,0,40h
end_:
