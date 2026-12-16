# Lifetime of ONE temporary verification build. No caller-supplied cleanup path.
function Invoke-PinewaterVerification {
    [CmdletBinding()]
    param([Parameter(Mandatory)][scriptblock]$Command)

    $ErrorActionPreference='Stop'
    $Base=[IO.Path]::GetFullPath((Join-Path ([IO.Path]::GetTempPath()) 'PinewaterBuilds'))
    [IO.Directory]::CreateDirectory($Base) | Out-Null
    $Id=[guid]::NewGuid().ToString('N')
    $Run=Join-Path $Base "verify-$Id"
    $Work=Join-Path $Run 'work'
    $Marker=Join-Path $Work '.owner'
    $Expected='Pinewater','Cache','Shipping'

    function Assert-VerificationDirectory([string]$Path) {
        $Item=Get-Item -LiteralPath $Path -Force
        if (!$Item.PSIsContainer -or ($Item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
            $Item.FullName -cne $Path -or (Resolve-Path -LiteralPath $Path).ProviderPath -cne $Path) {
            throw 'Unsafe verification directory. Stopping without cleanup.'
        }
    }

    Assert-VerificationDirectory $Base
    # Exclusive creation. A collision must fail before entering the cleanup block.
    New-Item -ItemType Directory -Path $Run | Out-Null
    New-Item -ItemType Directory -Path $Work | Out-Null
    Assert-VerificationDirectory $Run
    Assert-VerificationDirectory $Work
    # Keep the marker inside the exact directory handed to the command.
    $Owner=[IO.File]::Open($Marker,'CreateNew','Write','None')
    try {
        $Bytes=[Text.Encoding]::ASCII.GetBytes($Id)
        $Owner.Write($Bytes,0,$Bytes.Length)
    } finally {
        $Owner.Dispose()
    }
    $Lock=[IO.File]::Open($Marker,'Open','Read','Read')
    $TimedOut=$null
    try {
        & $Command $Work
    } catch [TimeoutException] {
        $TimedOut=$_
    } finally {
        try {
            # A timed-out child may still be writing into this directory.
            if ($TimedOut) {
                Write-Warning "Leaving verify-$Id intact until the process is checked locally."
                throw $TimedOut
            }
            Assert-VerificationDirectory $Base
            Assert-VerificationDirectory $Run
            Assert-VerificationDirectory $Work
            if ($Run -cne [IO.Path]::Combine($Base,"verify-$Id") -or
                $Work -cne [IO.Path]::Combine($Run,'work') -or
                $Marker -cne [IO.Path]::Combine($Work,'.owner') -or
                [IO.File]::ReadAllText($Marker) -cne $Id -or
                @(Get-ChildItem -LiteralPath $Run -Force).Count -ne 1) {
                throw 'Verification workspace ownership changed. Stopping without cleanup.'
            }

            # Preflight the whole tree before removing a single file. Never descend
            # into a junction, symlink or other reparse point, even on Windows PS 5.
            $Queue=[Collections.Generic.Queue[string]]::new()
            $Plan=[Collections.Generic.Stack[System.IO.FileSystemInfo]]::new()
            $Queue.Enqueue($Work)
            $Prefix=$Work+[IO.Path]::DirectorySeparatorChar
            while ($Queue.Count) {
                $Parent=$Queue.Dequeue()
                Assert-VerificationDirectory $Parent
                foreach ($Entry in (Get-ChildItem -LiteralPath $Parent -Force)) {
                    if ($Entry.FullName -ceq $Marker) { continue }
                    if (($Expected -and $Parent -ceq $Work -and $Entry.Name -notin $Expected) -or
                        !$Entry.FullName.StartsWith($Prefix,[StringComparison]::Ordinal) -or
                        $Entry.LinkType -or ($Entry.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
                        $Entry.Name -like 'release-*' -or $Entry.Name -like '*.zip' -or
                        $Entry.Name -like '*-SHA256.txt' -or $Entry.Name -eq '.git') {
                        throw "Unexpected verification content. Review verify-$Id locally."
                    }
                    $Plan.Push($Entry)
                    if ($Entry.PSIsContainer) { $Queue.Enqueue($Entry.FullName) }
                }
            }

            # Children precede their parents. A new entry makes its directory
            # nonempty and stops cleanup. No recursive or wildcard removal.
            $LastParent=$null
            while ($Plan.Count) {
                $Entry=$Plan.Pop()
                $Parent=[IO.Path]::GetDirectoryName($Entry.FullName)
                if ($LastParent -cne $Parent) {
                    for ($Dir=$Parent; $Dir -cne $Base; $Dir=[IO.Path]::GetDirectoryName($Dir)) {
                        Assert-VerificationDirectory $Dir
                    }
                    $LastParent=$Parent
                }
                if ($Entry -is [IO.DirectoryInfo]) {
                    [IO.Directory]::Delete($Entry.FullName,$false)
                } else {
                    [IO.File]::Delete($Entry.FullName)
                }
            }
        } finally {
            $Lock.Dispose()
        }
        [IO.File]::Delete($Marker)
        [IO.Directory]::Delete($Work,$false)
        [IO.Directory]::Delete($Run,$false)
    }
}
