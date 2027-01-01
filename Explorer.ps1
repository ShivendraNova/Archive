param([switch]$Remove)
$ErrorActionPreference = 'Stop'
$exe = Join-Path $PSScriptRoot 'Archive.exe'
if (!$Remove -and !(Test-Path -LiteralPath $exe)) { throw 'Place this script beside Archive.exe.' }
$root = 'Software\Classes\SystemFileAssociations'
foreach ($ext in '.zip','.rar','.7z','.tar','.gz','.xz','.bz2','.cab','.iso','.zst','.tgz','.001','*','Directory') {
    $base = if ($ext.StartsWith('.')) {"$root\$ext\shell"} else {"Software\Classes\$ext\shell"}
    $verbs = if ($ext.StartsWith('.')) {
        @{open='Open with Archive';extract='Archive - Extract files...';named='Archive - Extract to named folder';here='Archive - Extract Here';test='Archive - Test integrity'}
    } else { @{pack='Archive - Add to archive...'} }
    foreach ($mode in $verbs.Keys) {
        $key = "$base\ShivendraNova.Archive.$mode"
        if ($Remove) {
            [Microsoft.Win32.Registry]::CurrentUser.DeleteSubKeyTree($key,$false)
            continue
        }
        $entry = [Microsoft.Win32.Registry]::CurrentUser.CreateSubKey($key)
        $entry.SetValue('MUIVerb',$verbs[$mode])
        $entry.SetValue('Icon',('"{0}",0' -f $exe))
        $entry.SetValue('MultiSelectModel','Single')
        $command = $entry.CreateSubKey('command')
        $command.SetValue('',('"{0}" --{1} "%1"' -f $exe,$mode))
        $command.Close()
        $entry.Close()
    }
}
