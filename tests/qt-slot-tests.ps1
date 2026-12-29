param([string]$TestDirectory = $PSScriptRoot)
$ErrorActionPreference = 'Stop'

# Test bodies inside the two Q_MOC_RUN branches compile even when their
# declarations are missing. QtTest can only discover the declared slots.
$used = @{}
foreach ($suite in 'controller_tests.cpp','desktop_tests.cpp') {
    $source = Get-Content -LiteralPath (Join-Path $TestDirectory $suite) -Raw -Encoding utf8
    $branch = [regex]::Match($source,'(?ms)^#ifdef\s+Q_MOC_RUN\b(.*?)^#else\b(.*?)^#endif\b')
    if (!$branch.Success) { throw "$suite has no separate Qt slot inventory." }
    $declarations = @([regex]::Matches($branch.Groups[1].Value,'(?m)^[ \t]*void\s+(\w+)\s*\(\s*\)\s*;') |
        ForEach-Object { $_.Groups[1].Value })
    $fragments = [regex]::Matches($branch.Groups[2].Value,'(?m)^#include\s+"(\w+_cases\.inc)"')
    if (!$fragments.Count -or !$declarations.Count) { throw "Empty Qt slot inventory in $suite." }
    $slots = @(foreach ($include in $fragments) {
        $name = $include.Groups[1].Value
        if ($used.ContainsKey($name)) { throw "$name is included more than once." }
        $used[$name] = $suite
        $text = Get-Content -LiteralPath (Join-Path $TestDirectory $name) -Raw -Encoding utf8
        # Only direct class members. Local test doubles have deeper indentation.
        $methods = [regex]::Matches($text,'(?m)^(?:    |\t)void\s+(\w+)\s*\(\s*\)\s*\{')
        if (!$methods.Count) { throw "No test methods detected in $name." }
        foreach ($method in $methods) { $method.Groups[1].Value }
    })
    foreach ($difference in Compare-Object -ReferenceObject $declarations -DifferenceObject $slots -CaseSensitive) {
        $missing = if ($difference.SideIndicator -eq '=>') { 'Q_MOC_RUN declaration' } else { 'test definition' }
        throw "$suite is missing the $missing for $($difference.InputObject)."
    }
    Write-Host "Checked $($slots.Count) Qt methods in $($fragments.Count) files for $suite."
}
foreach ($file in Get-ChildItem -LiteralPath $TestDirectory -Filter '*_cases.inc' -File) {
    if (!$used.ContainsKey($file.Name)) { throw "$($file.Name) is missing from the Qt suites." }
}
