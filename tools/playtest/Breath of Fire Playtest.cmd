@echo off
rem Breath of Fire playtest (a developer's own copy; release builds never ship it). Put this beside the exe.
rem Everything lands in diagnostics\, stamped with the launch time:
rem   B key            bug mark: save state + screenshot + 3 s clip + map/position (mark-*)
rem   N key            a note for the last mark
rem   M key            copy for agent: mark-*-prompt.md, also on the clipboard
rem   session-*.txt    every map change, mark, rewind/state-load jump
rem   inputs-*.txt     every button change, so the session can be replayed exactly
rem   hashes-*.txt     a WRAM hash once a second
rem   gaps-*.txt       every interpreted (non-native) opcode
rem   console-*.txt    the game's own log
rem   start-saves-*    the save files this session started from (needed for replay)
rem Set BOF_ROM to the ROM's path, or keep the ROM path the launcher saved (pass --rom yourself).
cd /d "%~dp0"
if not exist diagnostics mkdir diagnostics
if not exist diagnostics\on.txt echo Playtest logging on. Delete this file to turn it off.> diagnostics\on.txt
for /f %%t in ('powershell -NoProfile -Command "Get-Date -Format yyyyMMdd-HHmmss"') do set T=%%t
if not defined T set T=session
xcopy /e /i /q /y saves "diagnostics\start-saves-%T%" >nul 2>&1
echo Breath of Fire is running. This window keeps the logs; close the game normally when you are done.
if defined BOF_ROM (
  "%~dp0BreathOfFireSNESRecomp.exe" --no-launcher --rom "%BOF_ROM%" %* > "diagnostics\console-%T%.txt" 2>&1
) else (
  "%~dp0BreathOfFireSNESRecomp.exe" --no-launcher %* > "diagnostics\console-%T%.txt" 2>&1
)
>> "diagnostics\console-%T%.txt" echo Game exited with code %ERRORLEVEL%
if exist crash_* move /y crash_* diagnostics\ >nul
if not defined BOF_NO_OPEN start "" "%~dp0diagnostics"
