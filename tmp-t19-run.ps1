param([string]$Bash)
Set-Location C:\home\code\extrode.com\bayan
"== host $env:COMPUTERNAME $(git log --oneline -1)"
"== dotnet test"
dotnet test -v q 2>&1 | Select-String -Pattern 'Passed!|Failed!|\[FAIL\]|error ' | ForEach-Object { $_.Line }
"== shell tests ($Bash)"
foreach ($t in Get-ChildItem scripts/selfhost/*.test.sh) {
  $rel = "scripts/selfhost/" + $t.Name
  $out = & $Bash $rel 2>&1 | Out-String
  if ($LASTEXITCODE -eq 0) { "${rel}: PASS" } else { "${rel}: FAIL $LASTEXITCODE"; ($out -split "`n" | Select-Object -Last 6) -join "`n" }
}
"== end outcome=done"
