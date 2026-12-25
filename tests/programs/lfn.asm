; long file names: made, written, found, their short name asked for and used, renamed, deleted, a folder entered. Exit code 0.
org 100h
%macro try 1
 stc
 int 21h
 mov cl,%1
 jc near bad
%endmacro
 mov ax,7139h
 mov dx,folder
 try 1
 mov ax,713bh
 mov dx,folder
 try 2
 mov ax,7147h
 xor dl,dl
 mov si,buffer
 try 3
 mov si,buffer
 mov di,folder
 mov cx,13
 repe cmpsb
 mov cl,4
 jne near bad
 mov ax,716ch
 mov bx,2
 xor cx,cx
 mov dx,12h
 mov si,long1
 try 5
 mov bx,ax
 mov ah,40h
 mov cx,5
 mov dx,long1
 try 6
 mov ah,3eh
 try 7
 mov ax,714eh
 mov cx,27h
 mov dx,wild
 mov di,data
 mov si,1
 try 8
 mov bx,ax
 mov ax,71a1h
 try 9
 mov si,data+44
 mov di,long1
 mov cx,22
 repe cmpsb
 mov cl,10
 jne near bad
 cmp word [data+32],5
 mov cl,11
 jne near bad
 mov ax,3d00h                 ; by its short name, the old call
 mov dx,data+304
 try 12
 mov bx,ax
 mov ah,3eh
 try 13
 mov ax,7156h
 mov dx,long1
 mov di,long2
 try 14
 mov ax,7143h
 xor bl,bl
 mov dx,long1
 int 21h
 mov cl,15
 jnc near bad
 mov ax,7160h                 ; the long name of a short one
 mov cx,2
 mov si,short2
 mov di,buffer
 try 16
 cmp word [buffer+16],'An'
 mov cl,17
 jne near bad
 mov ax,7141h
 xor si,si
 mov dx,long2
 try 18
 mov ax,713bh
 mov dx,up
 try 19
 mov ax,713ah
 mov dx,folder
 try 20
 mov ax,4c00h
 int 21h
bad: mov al,cl
 mov ah,4ch
 int 21h
folder db 'A new folder',0
long1 db 'My long file name.text',0
long2 db 'Another name.txt',0
short2 db 'ANOTHE~1.TXT',0
wild db '*.text',0
up db '..',0
buffer times 270 db 0
data times 320 db 0
