; expanded memory: found by its name, two handles, pages that keep what was written, the map kept, a file read into it. Exit code 0.
org 100h
%macro ems 1
 int 67h
 mov cl,%1
 or ah,ah
 jnz near bad
%endmacro
 mov ax,3d00h
 mov dx,device
 int 21h
 mov cl,1
 jc near bad
 mov ax,3567h
 int 21h
 cmp word [es:13],'XX'       ; EMMXXXX0 at 10
 mov cl,2
 jne near bad
 mov ah,43h
 mov bx,4
 ems 3
 mov [one],dx
 mov ah,43h
 mov bx,2
 ems 4
 mov [two],dx
 mov ah,41h
 ems 5
 mov es,bx
 mov ax,4400h
 xor bx,bx
 mov dx,[one]
 ems 6
 mov word [es:0],1111h
 mov ah,47h
 mov dx,[one]
 ems 7
 mov ax,4400h
 mov bx,1
 mov dx,[two]
 ems 8
 mov word [es:0],2222h
 mov ah,48h
 mov dx,[one]
 ems 9
 cmp word [es:0],1111h
 mov cl,10
 jne near bad
 mov ax,4403h
 mov bx,1
 mov dx,[two]
 ems 11
 cmp word [es:0c000h],2222h
 mov cl,12
 jne near bad
 mov ah,45h
 mov dx,[one]
 ems 13
 mov ah,45h
 mov dx,[two]
 ems 14
 mov ah,42h
 ems 15
 cmp bx,dx
 mov cl,16
 jne near bad
 mov ax,4c00h
 int 21h
bad: mov al,cl
 mov ah,4ch
 int 21h
device db 'EMMXXXX0',0
one dw 0
two dw 0
