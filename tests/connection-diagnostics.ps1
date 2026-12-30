param([string]$Executable = "$PSScriptRoot\..\build\Release\sftps.exe")
$ErrorActionPreference = 'Stop'
$Executable = (Resolve-Path -LiteralPath $Executable).Path
$testDir = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
New-Item -ItemType Directory -Path $testDir | Out-Null

# All endpoints and data are created locally; no real FTP server is contacted.
foreach ($case in @('refused', 'rejected', 'ssh', 'closed')) {
    $listener = [Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback, 0)
    $listener.Start()
    $port = $listener.LocalEndpoint.Port
    if ($case -eq 'refused') { $listener.Stop() }
    $config = Join-Path $testDir "$case.cfg"
    $log = Join-Path $testDir "$case.log"
    @"
[settings]
logfile=$log
[source]
rootdir=$testDir
[target]
protocol=ftp
ftpserver=127.0.0.1:$port
user=test
password=test
rootdir=/test
"@ | Set-Content -LiteralPath $config -Encoding ASCII
    $stdout = Join-Path $testDir "$case.stdout"
    $stderr = Join-Path $testDir "$case.stderr"
    $process = Start-Process -FilePath $Executable -ArgumentList "-config=`"$config`"" -WorkingDirectory $testDir -WindowStyle Hidden -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
    try {
        if ($case -ne 'refused') {
            for ($attempt = 0; $attempt -lt 3; $attempt++) {
                $accept = $listener.AcceptTcpClientAsync()
                if (-not $accept.Wait(20000)) { throw "Timed out accepting $case" }
                $client = $accept.Result
                if ($case -ne 'closed') {
                    $greeting = "421 Service unavailable`r`n"
                    if ($case -eq 'ssh') { $greeting = "SSH-2.0-TestServer`r`n" }
                    $bytes = [Text.Encoding]::ASCII.GetBytes($greeting)
                    $client.GetStream().Write($bytes, 0, $bytes.Length)
                }
                $client.Close()
            }
        }
        if (-not $process.WaitForExit(30000)) { throw "Timed out waiting for $case" }
        $output = Get-Content -LiteralPath $stdout -Raw
        $logged = Get-Content -LiteralPath $log -Raw
        $expected = switch ($case) {
            refused { 'Winsock 10061' }
            rejected { 'expected 2xx; received: 421 Service unavailable' }
            ssh { 'This endpoint speaks SSH/SFTP' }
            closed { '<no greeting; connection closed or read failed>' }
        }
        foreach ($text in @($output, $logged)) {
            if (-not $text.Contains($expected)) { throw "Missing diagnostic '$expected' for $case. Output: $text" }
            if (-not $text.Contains("127.0.0.1:$port")) { throw "Missing endpoint for $case" }
        }
        if ($process.ExitCode -eq 0) { throw "Unexpected success for $case" }
        Write-Output "PASS: $case diagnostic in console and log"
    }
    finally {
        $listener.Stop()
        if (-not $process.HasExited) { $process.Kill() }
        $process.Dispose()
    }
}
Write-Output "Generated test logs: $testDir"
