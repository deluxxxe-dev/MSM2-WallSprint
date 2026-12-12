# Stop MSM2 and every helper it leaves behind (PSPC SDK, crashpad), so Steam does not hang at "launching".
Get-Process Spider-Man2 -ErrorAction SilentlyContinue | Stop-Process -Force
Get-CimInstance Win32_Process | Where-Object { $_.ExecutablePath -like "*PSPC_SDK*" -or $_.ExecutablePath -like "*\Marvel's Spider-Man 2\Spider-Man2.exe" } |
  ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
Start-Sleep 5
$left = @(Get-CimInstance Win32_Process | Where-Object { $_.ExecutablePath -like "*PSPC_SDK*" -or $_.ExecutablePath -like "*\Marvel's Spider-Man 2\Spider-Man2.exe" })
"killgame left=$($left.Count)"
