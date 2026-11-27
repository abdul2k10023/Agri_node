[CmdletBinding()]
param(
    [ValidateSet('Sender', 'Receiver')][string]$Role = 'Sender',
    [switch]$Pristine
)

. (Join-Path $PSScriptRoot 'common.ps1')
$operationLock = Enter-ProjectOperation 'build'

Push-Location $ProjectRoot
try {
    Assert-ProjectEnvironment
    Set-ProjectEnvironment
    if ($Pristine) { Remove-ProjectBuild }
    $roleName = $Role.ToLowerInvariant()
    $buildDirectory = "build/$roleName"
    $buildArguments = @('-m', 'west', 'build', '-p', 'auto',
        '-b', $ProjectBoard, '-d', $buildDirectory, 'firmware')
    if (!(Test-Path -LiteralPath (Join-Path $ProjectRoot "$buildDirectory/build.ninja"))) {
        $buildArguments += @('--', '-GNinja', '-DCMAKE_EXPORT_COMPILE_COMMANDS=ON',
            "-DEXTRA_CONF_FILE=$roleName.conf")
    }
    Invoke-Checked $ProjectPython $buildArguments
    $image = Join-Path $ProjectRoot "$buildDirectory/zephyr/zephyr.uf2"
    if (!(Test-Path -LiteralPath $image)) { throw 'Build did not produce zephyr.uf2.' }
    Write-Host "UF2 ready: $image"
} finally {
    Pop-Location
    $operationLock.Dispose()
}

