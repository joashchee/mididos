@echo off
echo start %1 %2>OUT.TXT
set FOO=bar
echo %FOO% %%>>OUT.TXT
if exist T.BAT echo there>>OUT.TXT
if not exist NO.BAT echo not there>>OUT.TXT
CODE.COM
if errorlevel 8 echo eight>>OUT.TXT
if errorlevel 7 echo seven>>OUT.TXT
call SUB.BAT x
if "%1"=="one" goto on
echo wrong>>OUT.TXT
:on
md NEW
copy OUT.TXT NEW\COPY.TXT > NUL
cd NEW
if exist COPY.TXT echo copied>>..\OUT.TXT
del COPY.TXT
cd ..
rd NEW
command /c echo deeper>>OUT.TXT
echo end>>OUT.TXT
