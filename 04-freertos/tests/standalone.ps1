$ErrorActionPreference = 'Stop'
$oldSearch = $env:Path
$log = "evidence/sim/p04_standalone.log"
$i = 1
while (Test-Path -LiteralPath $log) {
    $i++
    $log = "evidence/sim/p04_standalone_$i.log"
}
$writer = [IO.StreamWriter]::new((Join-Path (Get-Location) $log), $false, [Text.UTF8Encoding]::new($false))
try {
    $env:Path = "$env:SystemRoot\System32;$env:SystemRoot"
    $writer.WriteLine('[SIM] PowerShell PATH restricted to Windows system directories')
    $bins = @(Get-ChildItem -Path build/monitor_*.exe -File)
    if (!$bins.Count) { throw "No monitor executables" }
    foreach ($bin in $bins) {
        $exe = "./build/" + $bin.Name
        $writer.WriteLine("$ " + $exe)
        & $exe | ForEach-Object { $writer.WriteLine($_) }
        $writer.WriteLine("exit=$LASTEXITCODE")
        if ($LASTEXITCODE) { throw "Standalone run failed for $exe" }
    }
    Write-Output "standalone runs=$($bins.Count) log=$log"
} finally {
    $env:Path = $oldSearch
    $writer.Dispose()
}
