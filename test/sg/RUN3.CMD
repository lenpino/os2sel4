@ECHO OFF
REM Spec SG, R1, third session: one run of SGR3.EXE per case. Run it from C:\SGR3.
VER > C:\SGR3\VER.TXT
FOR %%C IN (level99 sizes grown closed wronly devcon devnul stdout stdin piper pipew names level5) DO SGR3 %%C > C:\SGR3\%%C.TXT
CHKDSK E: > C:\SGR3\CHKDSK.TXT 2>&1
MD Y:\SGR3\SALIDA
COPY C:\SGR3\*.TXT Y:\SGR3\SALIDA\
ECHO RUN3: end
