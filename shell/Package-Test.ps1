$ErrorActionPreference='Stop'
$kit='C:\Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x64'
$thumb='7B568C411C42CA99A44D41E7DD4779FECB25E191'
$dir=(New-Item -Force -ItemType Directory build/identity).FullName
Copy-Item shell/AppxManifest.xml $dir
$icon=[System.Drawing.Icon]::new((Resolve-Path src/archive.ico).Path,256,256)
foreach($size in 150,44){
    $name=if($size -eq 150){'Logo.png'}else{'Small.png'}
    $image=[System.Drawing.Bitmap]::new($icon.ToBitmap(),$size,$size)
    $image.Save((Join-Path $dir $name),[System.Drawing.Imaging.ImageFormat]::Png)
    $image.Dispose()
}
& "$kit\makeappx.exe" pack /d $dir /p build/ArchiveMenu.msix /nv /o
if($LASTEXITCODE){throw 'Packaging failed'}
foreach($file in 'build/Direct/Archive.exe','build/Direct/archive-engine.exe','build/Direct/ArchiveMenu.dll','build/ArchiveMenu.msix'){
    & "$kit\signtool.exe" sign /fd SHA256 /sha1 $thumb $file
    if($LASTEXITCODE){throw "Signing failed for $file"}
}
