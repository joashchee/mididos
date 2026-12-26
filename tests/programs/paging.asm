; our own test: paging switched on with its tables where there is no memory. A real computer starts over. Here the machine ends, and only that.
; Argument t: the directory is in memory and the table it names is not.
org 100h
 xor eax,eax
 mov ax,cs
 shl eax,4
 add eax,2000h
 and eax,0fffff000h      ; a page of our own
 mov edi,eax
 mov ebx,7ffff000h       ; the directory, in no memory
 cmp byte [80h],0
 je set
 mov ebx,edi
 shr eax,4
 mov es,ax
 mov dword [es:0],7ffff007h
set:
 cli
 lidt [none]
 mov cr3,ebx
 mov eax,cr0
 or eax,80000001h
 mov cr0,eax
 jmp $+2
 mov al,[1234h]
 jmp $
none dw 0,0,0
