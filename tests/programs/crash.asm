; protected mode with no interrupt table, then an instruction that does not exist: a real computer starts over. Here the machine ends, and only that.
org 100h
 cli
 lidt [none]
 mov eax,cr0
 or al,1
 mov cr0,eax
 ud2
none dw 0,0,0
