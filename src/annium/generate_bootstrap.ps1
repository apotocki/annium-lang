# Reads bootstrap.ann and generates annium_bootstrap.generated.hpp
# Usage: powershell -File generate_bootstrap.ps1 -OutputFile <path>
# bootstrap.ann is read next to this script; annium.vcxproj passes an output file in its intermediate directory.

param(
    [Parameter(Mandatory = $true)][string]$OutputFile
)

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Definition
$inputFile = Join-Path $scriptDir "bootstrap.ann"

$content = Get-Content -Raw -Path $inputFile

$hpp = @"
// AUTO-GENERATED - do not edit manually.
// Source: bootstrap.ann

const char annium_bootstrap_code[] = R"#($content)#";
"@

$outputDir = Split-Path -Parent $OutputFile
if ($outputDir -and -not (Test-Path $outputDir)) {
    New-Item -ItemType Directory -Force -Path $outputDir | Out-Null
}

$utf8NoBom = New-Object System.Text.UTF8Encoding($false)
[System.IO.File]::WriteAllText($OutputFile, $hpp, $utf8NoBom)
Write-Host "Generated: $OutputFile"
