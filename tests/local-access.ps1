param([string]$Executable = "$PSScriptRoot\..\build\Release\sftps.exe")
$ErrorActionPreference = 'Stop'
$Executable = (Resolve-Path -LiteralPath $Executable).Path
$testRoot = Join-Path ([IO.Path]::GetTempPath()) ('sftps-local-' + [guid]::NewGuid())
$source = Join-Path $testRoot 'source'
$target = Join-Path $testRoot 'target'
$blocked = Join-Path $testRoot 'blocked'
$sourceAcl = $null
$blockedAcl = $null

function Invoke-Case($name, $destination, $dryRun) {
    $config = Join-Path $testRoot "$name.cfg"
    $log = Join-Path $testRoot "$name.log"
    $checkSetting = ''
    if ($dryRun) { $checkSetting = 'checkonly' }
    @"
[settings]
logfile="$log"
loglevel=verbose
mode=copy
$checkSetting
[source]
rootdir="$source"
[target]
rootdir="$destination"
"@ | Set-Content -LiteralPath $config -Encoding ASCII
    $output = (& $Executable "-config=$config" 2>&1 | Out-String)
    $exitCode = $LASTEXITCODE
    if (-not (Test-Path -LiteralPath $log)) { throw "$name produced no log (exit ${exitCode}): $output" }
    $logged = Get-Content -LiteralPath $log -Raw
    if ($output.Contains('Local target write check failed:')) {
        if ($name -ne 'blocked') { throw "$name failed: $output" }
    }
    if ($name -eq 'blocked') {
        if ($exitCode -eq 0) { throw 'Unwritable target unexpectedly succeeded' }
        foreach ($text in @($output, $logged)) {
            if (-not $text.Contains('Windows error 5:')) { throw "Missing access-denied diagnostic: $text" }
            if (-not $text.Contains($destination)) { throw "Missing target path: $text" }
        }
    } elseif ($exitCode -ne 0) {
        throw "$name returned ${exitCode}: $output"
    }
    Write-Output "PASS: $name"
}

try {
    New-Item -ItemType Directory -Path $source, $target, $blocked | Out-Null
    [IO.File]::WriteAllText((Join-Path $source 'payload.txt'), 'local access regression')
    $sourceAcl = Get-Acl -LiteralPath $source
    $blockedAcl = Get-Acl -LiteralPath $blocked
    $sid = [Security.Principal.WindowsIdentity]::GetCurrent().User
    $deny = [Security.AccessControl.FileSystemAccessRule]::new(
        $sid, [Security.AccessControl.FileSystemRights]::CreateFiles,
        [Security.AccessControl.AccessControlType]::Deny)
    foreach ($directory in @($source, $blocked)) {
        $acl = Get-Acl -LiteralPath $directory
        $acl.AddAccessRule($deny)
        Set-Acl -LiteralPath $directory -AclObject $acl
        $denied = $false
        try { [IO.File]::WriteAllText((Join-Path $directory 'must-not-write.txt'), 'probe') }
        catch [UnauthorizedAccessException] { $denied = $true }
        catch [System.Management.Automation.MethodInvocationException] {
            if ($_.Exception.InnerException -is [UnauthorizedAccessException]) { $denied = $true }
            else { throw }
        }
        if (-not $denied) { throw "Test setup did not deny writes to $directory" }
    }

    Invoke-Case 'read-only-source' $target 0
    if ([IO.File]::ReadAllText((Join-Path $target 'payload.txt')) -ne 'local access regression') {
        throw 'Source file was not copied correctly'
    }
    Invoke-Case 'blocked' $blocked 0
    Invoke-Case 'dry-run' $blocked 1
    if (@(Get-ChildItem -LiteralPath $blocked -Force).Count -ne 0) {
        throw 'Blocked target was modified'
    }
    if (@(Get-ChildItem -LiteralPath $testRoot -Filter '---testfile---*' -Recurse -Force).Count -ne 0) {
        throw 'Write probe was left behind'
    }
} finally {
    if ($sourceAcl) { Set-Acl -LiteralPath $source -AclObject $sourceAcl }
    if ($blockedAcl) { Set-Acl -LiteralPath $blocked -AclObject $blockedAcl }
    $resolved = [IO.Path]::GetFullPath($testRoot)
    $temp = [IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\') + '\'
    if (-not $resolved.StartsWith($temp, [StringComparison]::OrdinalIgnoreCase)) {
        throw 'Refusing cleanup outside the temporary directory'
    }
    if (Test-Path -LiteralPath $resolved) { Remove-Item -LiteralPath $resolved -Recurse -Force }
}
