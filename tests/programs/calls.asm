; our own test, of what archivers, installers and disk caches rely on. Wants A typed after a second, then Alt and A. Exit code 0, else the number of the check.
org 100h
 mov ah,3ch                 ; 1: a name that ends in a backslash is no file. PKUNZIP asks, and makes the folder when it hears so
 xor cx,cx
 mov dx,folder
 int 21h
 mov cl,1
 jnc bad
 cmp ax,3
 jne bad
 mov ax,3501h               ; 2: F1h, an instruction Intel did not write down, is interrupt 1 (XPACK)
 int 21h
 push es
 push bx
 mov ax,2501h
 mov dx,one
 int 21h
 db 0f1h
after: pop dx
 pop ds
 mov ax,2501h
 int 21h
 push cs
 pop ds
 mov cl,2
 cmp byte [came],1
 jne bad
 mov ah,52h                 ; 3: the device drivers: NUL first, and the chain ends (SMARTDRV)
 int 21h
 add bx,22h
 mov cl,3
 cmp word [es:bx+10],'NU'
 jne bad
 mov dx,100
next: les bx,[es:bx]
 cmp bx,-1
 je ends
 dec dx
 jnz next
 jmp bad
ends: mov ax,0c08h          ; 4: empty the keyboard, then wait for a key: the key must be given, not emptied too (RAR)
 int 21h
 mov cl,4
 cmp al,'a'
 jne bad
 mov ah,12h                 ; 5: which of the Alt and Ctrl keys are down: none, then the left Alt (FreeDOS EDIT)
 int 16h
 mov cl,5
 or ax,ax
 jnz bad
 xor ah,ah
 int 16h
 mov ah,12h
 int 16h
 mov cl,6
 cmp ax,0208h
 jne bad
 mov ax,4c00h
 int 21h
bad: mov al,cl
 mov ah,4ch
 int 21h
one: push bp                ; it goes on after the instruction
 mov bp,sp
 cmp word [bp+2],after
 pop bp
 jne gone
 inc byte [cs:came]
gone: iret
came db 0
folder db 'FOLDER\',0
