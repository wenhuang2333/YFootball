$ErrorActionPreference = 'Stop'
$transcoder = $null
$api = $null
Push-Location $PSScriptRoot
try {
    Set-Location admin-web
    if (!(Test-Path node_modules/.bin/vite.cmd)) {
        npm.cmd ci
        if ($LASTEXITCODE) { throw "npm ci failed" }
    }
    Set-Location ../football-server
    go build -o transcoder.exe ./cmd/transcoder
    if ($LASTEXITCODE) { throw "Transcoder build failed" }
    go build -o data-server.exe ./cmd/server
    if ($LASTEXITCODE) { throw "go build failed" }
    $local = @{LISTEN_ADDR='127.0.0.1:12344'; ADMIN_PASSWORD=''; DATABASE_URL=''; GAME_SERVICE_KEY=''}
    $transcoder = Start-Process -FilePath (Resolve-Path ./transcoder.exe) -WindowStyle Hidden -PassThru -Environment $local
    $api = Start-Process -Environment $local -FilePath (Resolve-Path ./data-server.exe) -WindowStyle Hidden -PassThru
    Write-Host "Local test login: 111 / 111"
    Start-Sleep -Milliseconds 600
    if ($api.HasExited -or $transcoder.HasExited) { throw "API startup failed. Check port 12344 and DATABASE_URL." }
    Set-Location ../admin-web
    npm.cmd run dev -- --host 127.0.0.1 --strictPort
} finally {
    if ($api -and !$api.HasExited) { Stop-Process -Id $api.Id }
    if ($transcoder -and !$transcoder.HasExited) { Stop-Process -Id $transcoder.Id }
    Pop-Location
}

