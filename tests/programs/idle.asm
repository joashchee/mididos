; our own test: a program that waits for a key by asking, with some 2500 instructions between two questions, for five seconds. The machine must rest most of the
; time, on a slow computer too. With an option it does 200,000 between them, which is work: there it must not rest at all.
org 100h
 mov si,1
 cmp byte [80h],0
 je go
 mov si,80
go: xor ax,ax
 mov es,ax
 mov di,[es:46ch]
again: mov dx,si
outer: mov cx,1250
inner: dec cx
 jnz inner
 dec dx
 jnz outer
 mov ah,1
 int 16h
 mov ax,[es:46ch]
 sub ax,di
 cmp ax,91
 jb again
 mov ax,4c00h
 int 21h
