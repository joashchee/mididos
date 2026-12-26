; our own test: INT 25h and 26h say that there are no sectors to be had, and leave the flags on the stack as DOS does. Exit code 0 when it is so.
org 100h
 mov bp,sp
 mov ax,2                ; C:, its first sector
 mov cx,1
 xor dx,dx
 mov bx,buffer
 int 25h
 jnc bad
 popf
 cmp sp,bp
 jne bad
 cmp ax,8002h
 jne bad
 mov ax,2
 int 26h
 jnc bad
 popf
 cmp sp,bp
 jne bad
 mov ax,4c00h
 int 21h
bad: mov ax,4c01h
 int 21h
buffer:
