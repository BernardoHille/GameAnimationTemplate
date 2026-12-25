<#
.SYNOPSIS
    Acompanha o processo do Unreal Editor e, se ele terminar, registra o que o Windows sabe sobre o motivo.
.DESCRIPTION
    Somente leitura: não encerra, não reinicia e não altera nenhum processo ou configuração.
    Grava uma linha de memória por intervalo, direto no disco, para que a série sobreviva a um encerramento inesperado.
    Ao fim do processo, grava <saída>.diagnostico.json com o código de saída e os eventos do Windows daquele momento,
    inclusive os do Microsoft Defender, que não aparecem nos logs Application e System.
.PARAMETER ProcessId
    PID do editor. Padrão: o editor deste projeto.
.PARAMETER MaxMinutes
    Encerra o acompanhamento, sem tocar no editor, depois deste tempo.
#>
param(
    [int]$ProcessId,
    [double]$IntervalSeconds = 1,
    [double]$MaxMinutes = 60,
    [string]$OutputDirectory
)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
if (-not $ProcessId) {
    $project = Get-ChildItem -LiteralPath $projectRoot -Filter *.uproject | Select-Object -First 1
    $found = @(Get-CimInstance Win32_Process -Filter "Name='UnrealEditor.exe'" | Where-Object { $_.CommandLine -like "*$($project.Name)*" })
    if ($found.Count -ne 1) { throw "Esperado um editor deste projeto; encontrados $($found.Count)." }
    $ProcessId = $found[0].ProcessId
}
if (-not $OutputDirectory) { $OutputDirectory = Join-Path $projectRoot 'Saved\HumanMotion\Logs' }
New-Item -ItemType Directory -Force -Path $OutputDirectory | Out-Null

$process = Get-Process -Id $ProcessId
# Sem abrir o handle agora, o código de saída fica inacessível depois que o processo termina.
$null = $process.Handle
$started = $process.StartTime
$base = Join-Path $OutputDirectory ('editor_{0}_{1}' -f (Get-Date -Format 'yyyyMMdd-HHmmss'), $ProcessId)
$invariant = [Globalization.CultureInfo]::InvariantCulture
$csv = New-Object IO.StreamWriter("$base.csv", $false, (New-Object Text.UTF8Encoding($false)))
$csv.AutoFlush = $true
$csv.WriteLine('time,private_mb,working_set_mb,handles,threads,responding,free_ram_mb,free_commit_mb')
Write-Output "ACOMPANHANDO PID $ProcessId em $base.csv"

$deadline = (Get-Date).AddMinutes($MaxMinutes)
$peak = 0
try {
    while (-not $process.HasExited -and (Get-Date) -lt $deadline) {
        $process.Refresh()
        $system = Get-CimInstance Win32_OperatingSystem -Property FreePhysicalMemory, FreeVirtualMemory
        try {
            $private = $process.PrivateMemorySize64 / 1MB
            $peak = [Math]::Max($peak, $private)
            $row = @((Get-Date).ToString('yyyy-MM-ddTHH:mm:ss.fff', $invariant), $private.ToString('F0', $invariant),
                ($process.WorkingSet64 / 1MB).ToString('F0', $invariant), $process.HandleCount, $process.Threads.Count, [int]$process.Responding,
                ($system.FreePhysicalMemory / 1KB).ToString('F0', $invariant),
                ($system.FreeVirtualMemory / 1KB).ToString('F0', $invariant))
            $csv.WriteLine($row -join ',')
        }
        catch [InvalidOperationException] { break }
        Start-Sleep -Milliseconds ([int]($IntervalSeconds * 1000))
    }
}
finally { $csv.Dispose() }

if (-not $process.HasExited) {
    Write-Output ("FIM DO ACOMPANHAMENTO: editor ainda aberto; pico de {0:F0} MB privados." -f $peak)
    exit 0
}

$process.WaitForExit()
$ended = $process.ExitTime
# Logo após o encerramento, o Windows pode ainda informar a data zero; com ela, a busca abaixo traria eventos de meses atrás.
if ($ended -lt $started) { $ended = Get-Date }
# O Defender registra a remediação até alguns segundos depois de encerrar o processo.
Start-Sleep -Seconds 8
$from = $ended.AddSeconds(-30)
$logs = @{
    'Application'                                             = @(1000, 1001, 1002, 1005, 1026)
    'System'                                                  = @(26, 41, 1001, 2004, 4101, 6008)
    'Microsoft-Windows-Windows Defender/Operational'          = @(1006, 1007, 1008, 1015, 1116, 1117, 1118, 1119, 1121, 1123, 1127)
    'Microsoft-Windows-Resource-Exhaustion-Detector/Operational' = @(2004)
}
$events = @()
$unreadable = @()
foreach ($log in $logs.Keys) {
    try {
        $events += Get-WinEvent -FilterHashtable @{ LogName = $log; Id = $logs[$log]; StartTime = $from } -ErrorAction Stop | ForEach-Object {
            [ordered]@{ time = $_.TimeCreated.ToString('o'); log = $log; id = $_.Id; provider = $_.ProviderName
                mentionsEditor = [bool]($_.Message -match "UnrealEditor|pid:$ProcessId\b"); message = $_.Message }
        }
    }
    catch { if ($_.FullyQualifiedErrorId -notlike 'NoMatchingEventsFound*') { $unreadable += $log } }
}
$crashes = @(Get-ChildItem -LiteralPath (Join-Path $projectRoot 'Saved\Crashes') -Directory -ErrorAction SilentlyContinue |
    Where-Object { $_.LastWriteTime -ge $from } | ForEach-Object { $_.Name })
$report = [ordered]@{
    processId = $ProcessId; started = $started.ToString('o'); ended = $ended.ToString('o'); exitCode = $process.ExitCode
    peakPrivateMB = [int]$peak; crashFolders = $crashes; unreadableLogs = $unreadable; events = @($events)
}
[IO.File]::WriteAllText("$base.diagnostico.json", ($report | ConvertTo-Json -Depth 5), (New-Object Text.UTF8Encoding($false)))
Write-Output ("EDITOR TERMINOU às {0:HH:mm:ss.fff}, código {1}; {2} evento(s) do Windows, {3} citam o editor; {4} crash dump(s). {5}.diagnostico.json" -f
    $ended, $process.ExitCode, $events.Count, @($events | Where-Object { $_.mentionsEditor }).Count, $crashes.Count, $base)
# O Defender encerra o editor com código 0: sem olhar os eventos, isso passaria por saída normal.
$suspect = @($events | Where-Object { $_.mentionsEditor }).Count -gt 0
exit ([int]($process.ExitCode -ne 0 -or $crashes.Count -gt 0 -or $suspect))
