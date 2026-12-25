; the speaker: 1000 Hz for half a second by the timer, then 500 Hz for half a second by moving the line alone
org 100h
 mov al,0b6h
 out 43h,al
 mov ax,1193
 out 42h,al
 mov al,ah
 out 42h,al
 in al,61h
 or al,3
 out 61h,al
 mov cx,9
 call ticks
 in al,61h
 and al,0fch
 out 61h,al
 mov si,500                  ; half waves of 1 ms, counted on the timer
 cli
half: xor al,2
 out 61h,al
 push ax
 call ms
 pop ax
 dec si
 jnz half
 sti
 and al,0fch
 out 61h,al
 mov cx,6
 call ticks
 mov ax,4c00h
 int 21h
ticks: xor ax,ax
 mov es,ax
 mov bx,[es:46ch]
t1: hlt
 cmp bx,[es:46ch]
 je t1
 loop ticks
 ret
count: mov al,0
 out 43h,al
 in al,40h
 mov ah,al
 in al,40h
 xchg al,ah
 ret
ms: call count
 mov bx,ax
m1: call count
 mov dx,bx
 sub dx,ax
 cmp dx,2386                 ; the timer counts by two in mode 3
 jb m1
 ret
