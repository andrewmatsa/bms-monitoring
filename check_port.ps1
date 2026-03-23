# Скрипт для перевірки COM портів
Write-Host "Перевірка COM портів..." -ForegroundColor Cyan
Get-PnpDevice -Class Ports | Where-Object {$_.Status -eq "OK"} | Format-Table FriendlyName, InstanceId -AutoSize

Write-Host "`nСписок COM портів:" -ForegroundColor Yellow
[System.IO.Ports.SerialPort]::GetPortNames() | ForEach-Object {
    Write-Host "  COM порт: $_" -ForegroundColor Green
}

Write-Host "`nДля закриття процесів, що використовують COM4, виконайте:" -ForegroundColor Cyan
Write-Host "  Get-Process | Where-Object {`$_.Path -like '*COM*'} | Stop-Process -Force" -ForegroundColor Yellow

