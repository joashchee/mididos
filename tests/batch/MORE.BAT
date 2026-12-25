@echo off
echo pear> L1.TXT
echo fig>> L1.TXT
echo kiwi> L2.TXT
for %%f in (L?.TXT end) do echo [%%f]>> OUT2.TXT
for %%n in (1 2) do if %%n==2 echo two %1>> OUT2.TXT
echo 50%% "a | b" | READ >> OUT2.TXT
READ < L1.TXT >> OUT2.TXT
READ < NUL >> OUT2.TXT
type L2.TXT | READ | READ >> OUT2.TXT
copy L1.TXT+L2.TXT L3.TXT > NUL
type L3.TXT >> OUT2.TXT
md SUB2
if exist SUB2\NUL echo folder>> OUT2.TXT
if not exist SUB3\NUL echo no folder>> OUT2.TXT
rd SUB2
READ < NO.TXT >> OUT2.TXT
rem nothing > NEVER.TXT
for %%x in (a b) do goto out
echo wrong>> OUT2.TXT
:out
echo.>> OUT2.TXT
MKDIR.COM < L2.TXT >> OUT2.TXT
