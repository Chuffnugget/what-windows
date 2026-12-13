function Test-OnPrivateDesktop {
    if ($env:WHAT_TEST_DESKTOP -cnotmatch '^WHAT\.Tests\.[0-9a-f]{32}$') { return $false }
    if (!('WhatTestDesktop' -as [type])) { Add-Type -Path (Join-Path $PSScriptRoot 'TestDesktop.cs') }
    return [WhatTestDesktop]::IsCurrent($env:WHAT_TEST_DESKTOP)
}
