param([string]$Executable,[string]$Output)
$ErrorActionPreference='Stop'
$cases=[ordered]@{
    'warp-viewport'=@('--verify','--warp','--validation')
    'warp-text'=@('--verify-text','--warp','--validation')
    'warp-ime'=@('--verify-ime','--warp','--validation')
    'warp-platform'=@('--verify-platform','--warp','--validation')
    'physical-viewport'=@('--verify','--validation')
    'physical-text'=@('--verify-text','--validation')
    'physical-ime'=@('--verify-ime','--validation')
    'physical-platform'=@('--verify-platform','--validation')
    'physical-profiler'=@('--verify-frame-profiler','--validation')
    'physical-theme'=@('--verify-theme-editor','--validation')
}
$results=@()
foreach($entry in $cases.GetEnumerator()){
    $arguments=$entry.Value
    & $Executable @arguments *> (Join-Path $Output "$($entry.Key).log")
    $code=$LASTEXITCODE
    $results+=@{case=$entry.Key; args=$arguments; exit_code=$code}
    Write-Output "$($entry.Key) exit=$code"
    Get-Content (Join-Path $Output "$($entry.Key).log") -Tail 1
}
$results | ConvertTo-Json -Depth 5 | Set-Content (Join-Path $Output 'summary.json') -Encoding utf8
if($results | Where-Object exit_code -ne 0){exit 1}
