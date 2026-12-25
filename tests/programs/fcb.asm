; files by control block. Started with: one.txt d:*.dat  Exit code 0, or the number of the check that failed.
org 100h
%macro call_ 2                ; the call, what AL must be
 mov ah,%1
 mov dx,fcb
 int 21h
 cmp al,%2
%endmacro
%macro sure 1                 ; equal, or it ends with this number
 mov cl,%1
 jne near bad
%endmacro
 mov si,5ch                   ; the two words after the name, made into blocks by DOS
 mov di,first
 mov cx,12
 repe cmpsb
 sure 1
 mov si,6ch
 mov di,second
 mov cx,12
 repe cmpsb
 sure 2
 mov ax,2901h                 ; the same by hand
 mov si,typed
 mov di,fcb
 int 21h
 cmp al,0
 sure 3
 cmp si,typed_end
 sure 4
 call_ 0fh,0ffh               ; not there yet
 sure 5
 call_ 16h,0
 sure 6
 cmp byte [fcb],3             ; the drive it is on: C:
 sure 7
 cmp word [fcb+14],128
 sure 8
 mov word [fcb+14],16
 mov byte [fcb+32],0
 mov dx,data
 mov ah,1ah
 int 21h
 mov cx,3                     ; three records of 16: 'a', 'b', 'c'
 mov al,'a'
w: push cx
 push ax
 mov di,data
 mov cx,16
 rep stosb
 call_ 15h,0
 sure 9
 pop ax
 inc al
 pop cx
 loop w
 cmp byte [fcb+32],3
 sure 10
 cmp word [fcb+16],48
 sure 11
 mov word [fcb+33],2          ; the file ends after 40 bytes: records of 8, five of them
 mov byte [fcb+35],0
 mov byte [fcb+36],0
 mov word [fcb+14],8
 mov word [fcb+33],5
 xor cx,cx
 call_ 28h,0
 sure 12
 cmp word [fcb+16],40
 sure 13
 call_ 10h,0
 sure 14
 mov word [fcb+14],16         ; its size in records of 16, rounded up
 call_ 23h,0
 sure 15
 cmp word [fcb+33],3
 sure 16
 call_ 0fh,0
 sure 17
 mov word [fcb+14],16
 mov word [fcb+33],1          ; the second record by its number
 call_ 21h,0
 sure 18
 cmp word [data+14],'bb'
 sure 19
 call_ 14h,0                  ; and in order: the same one again, as 21h does not go on
 sure 20
 cmp word [data],'bb'
 sure 21
 call_ 14h,3                  ; a part, filled up with zeros
 sure 22
 cmp word [data+6],'cc'
 sure 23
 cmp word [data+8],0
 sure 24
 call_ 14h,1                  ; the end
 sure 25
 call_ 24h,0                  ; where it is, as a number
 cmp word [fcb+33],3
 sure 26
 mov word [fcb+33],0          ; ten records, and there are three
 mov cx,10
 call_ 27h,3
 mov bx,cx
 sure 27
 cmp bx,3
 sure 28
 cmp word [fcb+33],3
 sure 29
 cmp word [data+16],'bb'
 sure 30
 call_ 10h,0
 sure 31
 mov si,names                 ; TWO.A and THREE.A
 mov cx,2
m: push cx
 mov di,fcb+1
 mov cx,11
 rep movsb
 push si
 call_ 16h,0
 sure 32
 call_ 10h,0
 sure 33
 pop si
 pop cx
 loop m
 mov di,fcb+1                 ; T*.A becomes T*.B
 mov si,wild
 mov cx,11
 rep movsb
 mov di,fcb+17
 mov cx,11
 rep movsb
 call_ 17h,0
 sure 34
 mov byte [fcb+9],'B'
 call_ 11h,0
 sure 35
 cmp word [data+1],'TH'       ; the entry: drive, name, attributes, time, date, size
 sure 36
 cmp byte [data],3
 sure 37
 call_ 12h,0
 sure 38
 cmp word [data+1],'TW'
 sure 39
 call_ 12h,0ffh
 sure 40
 call_ 13h,0
 sure 41
 call_ 13h,0ffh               ; none left
 sure 42
 mov dx,long_                 ; an extended block: folders too
 mov ah,11h
 int 21h
 cmp al,0
 sure 43
 cmp byte [data],0ffh
 sure 44
 cmp word [data+7+1],'FO'
 sure 45
 cmp byte [data+7+12],10h
 sure 46
 mov dx,every                 ; found and deleted, one after another, by the later calls
 xor cx,cx
 mov ah,4eh
 int 21h
 mov bx,0
 jc done
d1: inc bx
 mov dx,data+30
 mov ah,41h
 int 21h
 mov cl,47
 jc bad
 mov ah,4fh
 int 21h
 jnc d1
done: cmp bx,5
 sure 48
 mov ax,4c00h
 int 21h
bad: mov al,cl
 mov ah,4ch
 int 21h
first db 0,'ONE     TXT'
second db 4,'????????DAT'
typed db ' one.txt'
typed_end db ' ',0
names db 'TWO     A  THREE   A  '
wild db 'T???????A  ','????????B  '
every db '*.TMP',0
long_ db 0ffh,0,0,0,0,0,10h, 0,'FOLDER     '
 times 40 db 0
fcb times 44 db 0
data times 512 db 0
