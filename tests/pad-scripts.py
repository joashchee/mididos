#!/usr/bin/env python3
"""Writes the pad scripts tests/test_linux.sh plays: "ms button N 0|1" and "ms shot N 0" lines.  usage: pad-scripts.py type|keymap|bracket|notice"""
import sys
B, A, X, Y, L1, R1, L2, R2, UP, DOWN, LEFT, RIGHT, SELECT, START, L3, R3, FN = range(17)
t, out = 6000, []
def press(b, wait=250):
    global t
    out.append(f"{t} button {b} 1"); out.append(f"{t + 80} button {b} 0"); t += wait
def shot(n):
    global t
    out.append(f"{t} shot {n} 0"); t += 300
row = col = 0
def goto(r, c):   # the on-screen keyboard's cursor
    global row, col
    while row != r:
        press(DOWN); row = (row + 1) % 6
    while col != c:
        press(RIGHT); col = (col + 1) % 10
    press(A)
if sys.argv[1] == "type":
    press(R3, 500)
    goto(3, 6); goto(2, 2); goto(5, 5); goto(2, 0)          # "md a" on the abc layer
    shot(1)
    press(START, 1500); press(B, 500)                        # Enter, close the keyboard
    out.append(f"{t} button {SELECT} 1"); out.append(f"{t} button {START} 1")   # held: leave
elif sys.argv[1] == "bracket":                               # L1 then R2, released in the other order: `]`
    out.append(f"{t} button {L1} 1"); out.append(f"{t + 100} button {R2} 1")
    out.append(f"{t + 200} button {L1} 0"); out.append(f"{t + 300} button {R2} 0")
elif sys.argv[1] == "notice":                                # notices at 8 s (info) and 9 s (error); A dismisses the error and is used up; X is Backspace
    t = 10000; shot(1)                                       # the info notice
    t = 12500; shot(2)                                       # the error notice
    t = 13000; press(A, 1000); shot(3); press(X, 500)
else:
    out.append(f"{t} button {L1} 1"); out.append(f"{t + 100} button {R1} 1")
    out.append(f"{t + 200} button {R1} 0"); out.append(f"{t + 200} button {L1} 0"); t += 700
    shot(2)
    press(A, 500); shot(3)                                   # Keymap page
    press(A, 500); shot(4)                                   # choose a key for Up
    press(A, 500)                                            # "1"
    shot(5)
    press(B, 500); press(B, 500)                             # back to the menu, close
    press(B, 500)                                            # B is Esc: the program ends
print("\n".join(out))
