@echo off
rem Vide le cache des vignettes de l'Explorateur et le redemarre.
rem Seuls les dllhost.exe (processus isoles) qui ont charge fitslens.dll sont arretes,
rem ce qui libere la DLL pour une recompilation sans toucher aux autres applications.
taskkill /f /im explorer.exe >nul 2>&1
taskkill /f /fi "IMAGENAME eq dllhost.exe" /fi "MODULES eq fitslens.dll" >nul 2>&1
del /f /q "%LocalAppData%\Microsoft\Windows\Explorer\thumbcache_*.db" >nul 2>&1
start "" explorer.exe
echo Cache des vignettes vide.
