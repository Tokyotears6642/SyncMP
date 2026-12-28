@echo off
setlocal
call env.cmd || exit /b 1
cl %FLAGS% /c /Fo:build\\ src\client.cpp %REF%\sdk\shared\DynAddress.cpp %SAMP%\sampapi.cpp %SAMP%\CVector.cpp || exit /b 1
if not exist build\0.3.DL-1 mkdir build\0.3.DL-1
cl %FLAGS% /c /Fo:build\0.3.DL-1\\ %SAMP%\CPoint.cpp %SAMP%\CRect.cpp || exit /b 1
for %%v in (0.3.DL-1 0.3.7-R1 0.3.7-R3-1 0.3.7-R5-1) do (
  if not exist build\%%v mkdir build\%%v
  cl %FLAGS% /c /Fo:build\%%v\\ %SAMP%\%%v\CNetGame.cpp %SAMP%\%%v\CPlayerPool.cpp %SAMP%\%%v\CRemotePlayer.cpp %SAMP%\%%v\CVehiclePool.cpp %SAMP%\%%v\CGame.cpp %SAMP%\%%v\CPed.cpp %SAMP%\%%v\CEntity.cpp %SAMP%\%%v\CInput.cpp %SAMP%\%%v\CChat.cpp %SAMP%\%%v\CDialog.cpp %SAMP%\%%v\CConfig.cpp %SAMP%\%%v\CFonts.cpp || exit /b 1
)

cl %FLAGS% /c /Fo:build\0.3.DL-1\\ %SAMP%\0.3.DL-1\CCustomModels.cpp %SAMP%\0.3.DL-1\CScoreboard.cpp %SAMP%\0.3.DL-1\CObjectEdit.cpp %SAMP%\0.3.DL-1\CObjectSelection.cpp %SAMP%\0.3.DL-1\CTextDrawSelection.cpp || exit /b 1
