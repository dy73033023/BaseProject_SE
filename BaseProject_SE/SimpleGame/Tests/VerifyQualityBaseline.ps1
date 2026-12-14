param(
    [string]$SourceRoot = [IO.Path]::GetFullPath([IO.Path]::Combine($PSScriptRoot, '..'))
)

$ErrorActionPreference = 'Stop'
$manifestPath = [IO.Path]::Combine($SourceRoot, 'Tests', 'QualityBaseline.json')
$baseline = ConvertFrom-Json -InputObject ([IO.File]::ReadAllText($manifestPath))

foreach ($asset in $baseline.assets)
{
    $assetPath = [IO.Path]::Combine($SourceRoot, $asset.path)
    $algorithm = [Security.Cryptography.SHA256]::Create()
    $assetStream = $null
    try
    {
        $assetStream = [IO.File]::OpenRead($assetPath)
        $hash = [BitConverter]::ToString($algorithm.ComputeHash($assetStream)).Replace('-', '')
        if ($hash -ine $asset.sha256)
        {
            throw ('Asset baseline mismatch: ' + $asset.path)
        }
    }
    finally
    {
        if ($null -ne $assetStream)
        {
            $assetStream.Dispose()
        }
        $algorithm.Dispose()
    }
}

Write-Output ('Asset baseline verified: ' + $baseline.assets.Count + ' files.')
