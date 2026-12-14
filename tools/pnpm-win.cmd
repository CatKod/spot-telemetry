@echo off
REM Chay pnpm voi PATH GON tren may Windows nay.
REM
REM HAI VAN DE CUA MAY NAY, deu la van de moi truong chu khong phai cua repo:
REM   1. `C:\Program Files\nodejs\` (co dau gach cheo cuoi) nam trong PATH —
REM      PowerShell tu resolve duoc, nhung tien trinh con ma pnpm sinh ra thi
REM      khong, nen moi script bao "'node' is not recognized".
REM   2. PATH he thong co ~138 muc. Khi pnpm spawn tiep tien trinh con, bien nay
REM      bi cat bot va `git` roi ra ngoai -> "spawnSync git ENOENT".
REM
REM Cach xu ly: dung mot PATH ngan, chi gom dung nhung gi script can. Khong dung
REM `%PATH%` vi do la nguon cua ca hai van de.
REM
REM File nay chi de chay tren may dev; CI (Linux) khong dung den.
setlocal
set "PATH=C:\Program Files\nodejs;%APPDATA%\npm;C:\Windows\system32;C:\Windows;D:\Program Files\Git\cmd"
call "%APPDATA%\npm\pnpm.cmd" %*
exit /b %ERRORLEVEL%
