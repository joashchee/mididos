; our own test: the time a program makes of the BIOS's ticks and the timer's count never goes back, with interrupts on or off, and no tick is
; lost while it copies memory in large blocks. A program that has turned interrupts off and waits by asking the BIOS for the time or a key gets its
; ticks, and has them off still. PART=1 to 4 does one of them; without it, all.
org 100h
%ifndef PART
%define PART 0
%endif
TICKS equ 46ch
 mov ax,40h
 mov fs,ax                  ; [fs:6ch] the ticks
 mov al,34h                 ; the timer counts down by ones, 65536 a tick
 out 43h,al
 xor al,al
 out 40h,al
 out 40h,al
 xor ax,ax
 mov ds,ax
 mov es,ax
%if PART=0 || PART=1
 call begin
on: mov ebx,[fs:6ch]
 xor al,al
 out 43h,al
 in al,40h
 mov cl,al
 in al,40h
 mov ch,al
 cmp ebx,[fs:6ch]           ; a tick came in between: again
 jne on
 mov al,1
 call later
 jb on
%endif
%if PART=0 || PART=2
 call begin
off: cli
 xor al,al
 out 43h,al
 mov al,0ah                 ; which interrupts wait
 out 20h,al
 in al,20h
 mov dl,al
 in al,40h
 mov cl,al
 in al,40h
 mov ch,al
 mov ebx,[fs:6ch]
 sti
 test dl,1
 jz none
 cmp cx,8000h               ; the count has begun anew and its tick is not counted yet
 jb none
 inc ebx
none:
 mov al,2
 call later
 jb off
%endif
%if PART=0 || PART=3
 call begin
 mov ah,2ch
 int 21h
 call hundredths
 mov [cs:clock],eax
copy: mov bp,16              ; 2 MB above the first, onto itself (this machine lets real mode reach it)
more: mov esi,200000h
 mov edi,esi
 mov ecx,80000h
 a32 rep movsd
 dec bp
 jnz more
 mov eax,[fs:6ch]
 sub eax,[cs:start]
 mov [cs:ticks],eax
 mov ah,2ch
 int 21h
 call hundredths
 sub eax,[cs:clock]
 jns same_day
 add eax,8640000
same_day:
 cmp eax,150
 jb copy
 imul eax,eax,182           ; 18.2 ticks a second
 xor edx,edx
 mov ecx,1000
 div ecx
 sub eax,[cs:ticks]
 cmp eax,2
 mov al,3
 jg bad
%endif
%if PART=0 || PART=4
 cli
 xor ax,ax
 int 1ah
 lea bx,[edx+3]             ; three ticks on
time: xor ax,ax
 int 1ah
 cmp dx,bx
 jne time
 pushf
 pop ax
 test ah,2
 mov al,4
 jnz bad
 mov ebx,[fs:6ch]
 add ebx,3
key: mov ah,1
 int 16h
 cmp [fs:6ch],ebx
 jb key
 pushf
 pop ax
 test ah,2
 mov al,5
 jnz bad
 sti
%endif
 xor al,al
bad:
 push ax
 mov al,36h                 ; the timer as it was
 out 43h,al
 xor al,al
 out 40h,al
 out 40h,al
 pop ax
 mov ah,4ch
 int 21h
begin:                      ; at a tick
 mov eax,[fs:6ch]
wait1: cmp eax,[fs:6ch]
 je wait1
 mov eax,[fs:6ch]
 mov [cs:start],eax
 mov dword [cs:last],0
 ret
later:                      ; ticks EBX, count CX: after the last time, or AL is the error. Carry while there is more to do
 sub ebx,[cs:start]
 mov edx,ebx
 shl edx,16
 not cx
 mov dx,cx
 cmp edx,[cs:last]
 jb bad
 mov [cs:last],edx
 cmp ebx,30
 ret
hundredths:                 ; of the day, in EAX
 movzx eax,ch
 imul eax,eax,60
 movzx ebx,cl
 add eax,ebx
 imul eax,eax,60
 movzx ebx,dh
 add eax,ebx
 imul eax,eax,100
 movzx ebx,dl
 add eax,ebx
 ret
start: dd 0
last: dd 0
ticks: dd 0
clock: dd 0
