; names that are not ASCII: given and taken in code page 437; a file keeps its short name when others go, and when its folder is renamed. Exit code 0.
org 100h
%macro try 1
 stc
 int 21h
 mov cl,%1
 jc near bad
%endmacro
%macro no 1
 clc
 int 21h
 mov cl,%1
 jnc near bad
%endmacro
 mov ax,714eh
 mov cx,27h
 mov dx,wild
 mov di,data
 mov si,1
 try 1
 mov bx,ax
 mov si,data+44               ; the first by the host's order: Cafe with a grave accent
 mov di,grave
 mov cx,11
 repe cmpsb
 mov cl,2
 jne near bad
 mov ax,71a1h
 try 3
 mov ah,41h
 mov dx,one
 try 4
 mov ax,3d00h
 mov dx,one
 no 5
 mov ax,3d00h                 ; still the other one, by the name it had
 mov dx,two
 try 6
 mov bx,ax
 mov ah,3eh
 try 7
 mov ax,7160h
 mov cx,2
 mov si,two
 mov di,buffer
 try 8
 mov si,buffer+3
 mov di,acute
 mov cx,11
 repe cmpsb
 mov cl,9
 jne near bad
 mov ax,716ch                 ; a new one
 mov bx,2
 xor cx,cx
 mov dx,12h
 mov si,made
 try 10
 mov bx,ax
 mov ah,3eh
 try 11
 mov ax,716ch                 ; there in either case
 xor bx,bx
 mov dx,1
 mov si,again
 try 12
 mov bx,ax
 mov ah,3eh
 try 13
 mov ax,716ch                 ; its accent written apart by the host
 xor bx,bx
 mov dx,1
 mov si,apart
 try 14
 mov bx,ax
 mov ah,3eh
 try 15
 mov ax,7156h
 mov dx,two
 mov di,tilde
 try 16
 mov ah,41h                   ; in a folder that is then renamed
 mov dx,in1
 try 17
 mov ax,7156h
 mov dx,sub1
 mov di,sub2
 try 18
 mov ax,3d00h
 mov dx,in2
 try 19
 mov bx,ax
 mov ah,3eh
 try 20
 mov ax,3d00h
 mov dx,in0
 no 21
 mov ax,3d00h                 ; no such letters: its short name only
 mov dx,none
 try 22
 mov ax,4c00h
 int 21h
bad: mov al,cl
 mov ah,4ch
 int 21h
wild db '*x.mid',0
one db 'CAFX~1.MID',0
two db 'CAFX~2.MID',0
grave db 'Caf',8Ah,' x.mid',0
acute db 'Caf',82h,' x.mid',0
made db 'Cr',8Ah,'me ',90h,'t',82h,'.text',0
again db 'CR',8Ah,'ME ',82h,'T',90h,'.TEXT',0
apart db 'Zo',89h,'.mid',0
tilde db 'Ni',0A4h,'o.mid',0
in1 db 'SUB\A~1.TXT',0
sub1 db 'SUB',0
sub2 db 'S',81h,'b 2',0
in2 db 'SB2~1\A~2.TXT',0
in0 db 'SB2~1\A~1.TXT',0
none db 'FILE~1.TXT',0
buffer times 270 db 0
data times 320 db 0
