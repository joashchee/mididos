; accents in 8.3 names by the old calls: made, found, renamed, opened by control block, a folder entered. Its option is a file to open. Exit code 0.
org 100h
%macro try 1
 stc
 int 21h
 mov cl,%1
 jc near bad
%endmacro
 mov ah,3ch                   ; in small letters
 xor cx,cx
 mov dx,made
 try 1
 mov bx,ax
 mov ah,3eh
 try 2
 mov ah,1ah
 mov dx,data
 int 21h
 mov ah,4eh
 mov cx,20h
 mov dx,wild
 try 3
 mov si,data+30               ; in capitals
 mov di,found
 mov cx,8
 repe cmpsb
 mov cl,4
 jne near bad
 mov ah,56h
 mov dx,found
 mov di,ring
 try 5
 mov ah,0fh
 mov dx,block
 int 21h
 mov cl,6
 or al,al
 jnz near bad
 mov ah,10h
 mov dx,block
 int 21h
 mov ah,3bh
 mov dx,folder
 try 7
 mov ah,47h
 xor dl,dl
 mov si,buffer
 try 8
 mov si,buffer
 mov di,capital
 mov cx,5
 repe cmpsb
 mov cl,9
 jne near bad
 mov ah,3bh
 mov dx,root
 try 10
 mov bl,[80h]                 ; the option: a name the host has in small letters
 xor bh,bh
 mov byte [81h+bx],0
 mov ax,3d00h
 mov dx,82h
 try 11
 mov bx,ax
 mov ah,3fh
 mov cx,1
 mov dx,buffer
 try 12
 cmp byte [buffer],'7'
 mov cl,13
 jne near bad
 mov ax,4c00h
 int 21h
bad: mov al,cl
 mov ah,4ch
 int 21h
made db 'm',81h,'s.txt',0
wild db 'M',81h,'*.TXT',0
found db 'M',9Ah,'S.TXT',0
ring db 86h,'s.txt',0
block db 0,8Fh,'S      TXT'
 times 30 db 0
folder db 0A4h,'and',0A3h,0
capital db 0A5h,'AND',0A3h
root db '\',0
buffer times 80 db 0
data times 50 db 0
