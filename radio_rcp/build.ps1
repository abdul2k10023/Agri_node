[CmdletBinding()]
param()

. (Join-Path $PSScriptRoot 'common.ps1')
$operationLock = Enter-ProjectOperation 'radio-rcp-build'
Push-Location $ProjectRoot
try {
    Assert-ProjectEnvironment
    Set-ProjectEnvironment
    $manifestPath = & $ProjectPython -m west config --local manifest.path
    if ($LASTEXITCODE -ne 0 -or "$manifestPath" -ne 'radio_rcp') {
        throw 'Run radio_rcp\setup.ps1 to select the RCP dependency manifest.'
    }
    $buildDirectory = 'build/radio_rcp'
    $buildArguments = @('-m', 'west', 'build', '-p', 'auto', '-b', $ProjectBoard,
        '-d', $buildDirectory, 'radio_rcp')
    if (!(Test-Path -LiteralPath (Join-Path $ProjectRoot "$buildDirectory/build.ninja"))) {
        $buildArguments += @('--', '-GNinja', '-DCMAKE_EXPORT_COMPILE_COMMANDS=ON')
    }
    Invoke-Checked $ProjectPython $buildArguments
    $image = Join-Path $ProjectRoot "$buildDirectory/zephyr/zephyr.uf2"
    if (!(Test-Path -LiteralPath $image)) { throw 'RCP build did not produce zephyr.uf2.' }
    Write-Host "RCP UF2 ready: $image"
} finally {
    Pop-Location
    $operationLock.Dispose()
}
