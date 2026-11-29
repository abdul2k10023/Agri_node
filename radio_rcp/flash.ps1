[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][ValidateSet('USB', 'UART')][string]$Transport,
    [Parameter(Mandatory = $true)][ValidatePattern('^[A-Za-z]:[\\/]?$')][string]$Drive
)

. (Join-Path $PSScriptRoot 'common.ps1')
$operationLock = Enter-ProjectOperation 'radio-rcp-flash'
try {
    $transportName = $Transport.ToLowerInvariant()
    $image = Join-Path $ProjectRoot "build/radio_rcp/$transportName/zephyr/zephyr.uf2"
    if (!(Test-Path -LiteralPath $image -PathType Leaf)) {
        throw "RCP image missing. Run radio_rcp\build.ps1 -Transport $Transport first."
    }
    $destination = $Drive.Substring(0, 2) + '\'
    $marker = Join-Path $destination 'INFO_UF2.TXT'
    if (!(Test-Path -LiteralPath $marker -PathType Leaf)) {
        throw "No UF2 bootloader at $destination. Double-reset the radio and check its drive letter."
    }
    Get-Content -LiteralPath $marker
    Copy-Item -LiteralPath $image -Destination (Join-Path $destination 'zephyr.uf2') -ErrorAction Stop
    Write-Host "$Transport RCP UF2 copied. The board should reboot; verify OTBR communication afterwards."
} finally {
    $operationLock.Dispose()
}
