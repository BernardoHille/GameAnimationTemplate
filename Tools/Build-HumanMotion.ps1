<#
.SYNOPSIS
    Compila o alvo de editor do projeto com UnrealBuildTool.
.DESCRIPTION
    A engine é localizada pelo EngineAssociation do .uproject (registro do Epic Games Launcher ou de build próprio),
    portanto não há caminho fixo. Feche o editor antes de uma compilação completa: ele mantém as DLLs bloqueadas.
.PARAMETER CompileOnly
    Compila o módulo indicado sem ligar. Pode ser usado com o editor aberto.
.OUTPUTS
    Código de saída do UBT: 0 = sucesso.
#>
param(
    [string]$EngineRoot,
    [string]$CompileOnly
)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$project = Get-ChildItem -LiteralPath $projectRoot -Filter *.uproject | Select-Object -First 1
if (-not $project) { throw "Nenhum .uproject em $projectRoot. Instale o plugin sobre o template original." }

if (-not $EngineRoot) {
    $association = (Get-Content -LiteralPath $project.FullName -Raw | ConvertFrom-Json).EngineAssociation
    $custom = Get-ItemProperty -Path 'HKCU:\Software\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue
    if ($custom -and $custom.PSObject.Properties[$association]) { $EngineRoot = $custom.$association }
    else {
        $installed = Get-ItemProperty -Path "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$association" -ErrorAction SilentlyContinue
        if ($installed) { $EngineRoot = $installed.InstalledDirectory }
    }
}
if (-not $EngineRoot) { throw 'Unreal Engine não localizada. Informe -EngineRoot.' }

$buildBat = Join-Path $EngineRoot 'Engine\Build\BatchFiles\Build.bat'
if (-not (Test-Path -LiteralPath $buildBat)) { throw "Build.bat não encontrado em $EngineRoot" }

$arguments = @("$($project.BaseName)Editor", 'Win64', 'Development', "-Project=$($project.FullName)", '-WaitMutex', '-NoHotReloadFromIDE')
if ($CompileOnly) { $arguments += @("-Module=$CompileOnly", '-NoLink') }

& $buildBat @arguments
exit $LASTEXITCODE
