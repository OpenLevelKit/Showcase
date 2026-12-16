# Give UBT, the compiler and the cooker the same neutral roots. Only links in
# a fresh folder are removed. Never walk or remove the project or engine tree.
function Invoke-PinewaterBuildPaths {
    [CmdletBinding()]
    param([Parameter(Mandatory)][string]$EngineRoot,
          [Parameter(Mandatory)][scriptblock]$Command,
          [string]$ProjectRoot="$PSScriptRoot/..")

    $Project=(Get-Item -LiteralPath $ProjectRoot).FullName
    $Install=(Get-Item -LiteralPath $EngineRoot).FullName
    $Scratch=Join-Path ([IO.Path]::GetTempPath()) ("pv-"+[guid]::NewGuid().ToString("N"))
    $Subst=Join-Path $env:SystemRoot "System32/subst.exe"
    $Links=@()
    $Drive=$null
    $Token=[IO.Path]::GetRandomFileName()
    New-Item -ItemType Directory -Path $Scratch -ErrorAction Stop | Out-Null
    try {
        [IO.File]::WriteAllText("$Scratch\$Token","")
        foreach ($Pair in @{UE=$Install;Pinewater=$Project}.GetEnumerator()) {
            $Link=Join-Path $Scratch $Pair.Key
            New-Item -ItemType Junction -Path $Link -Target $Pair.Value -ErrorAction Stop | Out-Null
            $Links+=$Link
        }
        # Each process owns only a mapping it created successfully.
        foreach ($Letter in 'S','T','U','V','W','X','Y','P','Q','R') {
            $Candidate=$Letter+':'
            if ([IO.DriveInfo]::GetDrives().Name -contains "$Candidate\") { continue }
            & $Subst $Candidate $Scratch > $null
            if (!$LASTEXITCODE) { $Drive=$Candidate; break }
        }
        if (!$Drive -or ![IO.File]::Exists("$Drive\$Token")) {
            throw 'A free drive letter is required for a private Unreal build.'
        }
        & $Command "$Drive\UE" "$Drive\Pinewater"
    } finally {
        if ($Drive -and [IO.File]::Exists("$Drive\$Token")) {
            & $Subst $Drive /D > $null
            if ($LASTEXITCODE) { throw 'Could not release the temporary build drive.' }
        }
        foreach ($Link in $Links) {
            if ((Get-Item -LiteralPath $Link -Force).LinkType -ne 'Junction') {
                throw 'Unexpected temporary build link.'
            }
            [IO.Directory]::Delete($Link,$false)
        }
        [IO.File]::Delete("$Scratch\$Token")
        [IO.Directory]::Delete($Scratch,$false)
    }
}
