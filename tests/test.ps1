param([string]$Exe = (Join-Path $PSScriptRoot '..\dist\Files2FolderNext.exe'), [switch]$Shell)
$ErrorActionPreference = 'Stop'
$Exe = (Resolve-Path -LiteralPath $Exe).Path
$root = Join-Path ([IO.Path]::GetTempPath()) ('F2F test & () ^ % ! ' + [Guid]::NewGuid().ToString('N'))
[void][IO.Directory]::CreateDirectory($root)
$passed = 0
function Assert([bool]$ok,[string]$name) { if(-not $ok){throw "FAIL: $name"}; $script:passed++; Write-Host "PASS: $name" }
function Invoke-F2F([string[]]$Arguments,[int]$Expected=0) {
    $psi = New-Object Diagnostics.ProcessStartInfo
    $psi.FileName = $Exe
    $psi.UseShellExecute = $false
    # Windows file names cannot contain double quotes. Double terminal backslashes for CRT quoting.
    $psi.Arguments = (($Arguments | ForEach-Object { '"' + ($_ -replace '(\\+)$','$1$1') + '"' }) -join ' ')
    $p = [Diagnostics.Process]::Start($psi)
    try { if(-not $p.WaitForExit(30000)){ $p.Kill(); throw 'Process timed out' }; if($p.ExitCode -ne $Expected){throw "Exit code $($p.ExitCode), expected $Expected"} } finally { $p.Dispose() }
}
function New-Case([string]$Name){ $d=Join-Path $root $Name; [void][IO.Directory]::CreateDirectory($d); return $d }
function Put([string]$Path,[string]$Content='test'){[IO.File]::WriteAllText($Path,$Content)}
function Exists([string]$Path){return [IO.File]::Exists($Path)}
try {
    $vi=[Diagnostics.FileVersionInfo]::GetVersionInfo($Exe)
    Assert ($vi.FileVersion -eq '0.1.4.0' -and $vi.ProductVersion -eq '0.1.4.0' -and $vi.ProductName -eq 'Files2FolderNext' -and $vi.OriginalFilename -eq 'Files2FolderNext.exe' -and $vi.CompanyName -eq 'Files2FolderNext Project' -and $vi.FileDescription -eq 'Files 2 Folder Next - Move files into folders') 'EXE version metadata'
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class F2FIconCheck {
    // Each output is a pointer to one HICON, or NULL for the unused size.
    [DllImport("shell32.dll", EntryPoint="ExtractIconExW", CharSet=CharSet.Unicode, ExactSpelling=true, SetLastError=true)]
    private static extern uint ExtractLarge(string file, int index, out IntPtr large, IntPtr small, uint count);
    [DllImport("shell32.dll", EntryPoint="ExtractIconExW", CharSet=CharSet.Unicode, ExactSpelling=true, SetLastError=true)]
    private static extern uint ExtractSmall(string file, int index, IntPtr large, out IntPtr small, uint count);
    [DllImport("user32.dll", ExactSpelling=true)]
    private static extern bool DestroyIcon(IntPtr icon);


    [DllImport("shell32.dll", CharSet=CharSet.Unicode, ExactSpelling=true)]
    private static extern uint ExtractIconExW(string file, int index, IntPtr[] large, IntPtr[] small, uint count);
    public static string DiagnoseOriginalCall(string file) {
        IntPtr[] large = new IntPtr[1], small = new IntPtr[1];
        try {
            uint count = ExtractIconExW(file, 0, large, small, 1);
            return String.Format("Original combined check: count={0}, large={1}, small={2}",
                count, large[0] != IntPtr.Zero, small[0] != IntPtr.Zero);
        } finally {
            if (large[0] != IntPtr.Zero) DestroyIcon(large[0]);
            if (small[0] != IntPtr.Zero && small[0] != large[0]) DestroyIcon(small[0]);
        }
    }

    public static bool Check(string file, bool large, out string detail) {
        IntPtr icon = IntPtr.Zero;
        try {
            uint count = large ? ExtractLarge(file, 0, out icon, IntPtr.Zero, 1)
                               : ExtractSmall(file, 0, IntPtr.Zero, out icon, 1);
            int error = count == uint.MaxValue ? Marshal.GetLastWin32Error() : 0;
            detail = String.Format("count={0}, handle returned={1}", count, icon != IntPtr.Zero);
            if (count == uint.MaxValue) detail += ", Win32 error=" + error;
            return count == 1 && icon != IntPtr.Zero;
        } finally {
            if (icon != IntPtr.Zero) DestroyIcon(icon);
        }
    }
}
'@
    Write-Host ([F2FIconCheck]::DiagnoseOriginalCall($Exe))
    foreach($size in @('large','small')) {
        $detail=''
        $ok=[F2FIconCheck]::Check($Exe,($size -eq 'large'),[ref]$detail)
        Assert $ok "Embedded executable icon (${size}: $detail)"
    }
    $d=New-Case 'Unicode'
    $names=@('中文™ ᵀᴹ 😁 ( ＾∀＾ ) & % ! ^.mkv','日本語 한글 العربية русский café é.txt','multi.part.name.mp4','[括号] # $ + ; =.zip')
    foreach($n in $names){$p=Join-Path $d $n; Put $p $n; Invoke-F2F @('--quiet','--',$p); $dest=Join-Path (Join-Path $d ([IO.Path]::GetFileNameWithoutExtension($n))) $n; Assert ((Exists $dest) -and -not (Exists $p) -and ([IO.File]::ReadAllText($dest) -ceq $n)) "Unicode exact name and content: $n"}
    $d=New-Case 'No extension'; $p=Join-Path $d 'README'; Put $p; Invoke-F2F @('--quiet','--',$p); Assert (Exists (Join-Path $d 'README~\README')) 'Extensionless source'
    $p=Join-Path $d '.gitignore'; Put $p; Invoke-F2F @('--quiet','--',$p); Assert (Exists (Join-Path $d '.gitignore~\.gitignore')) 'Leading-dot source'
    $d=New-Case 'Directory'; $p=Join-Path $d '目录 😺'; [void][IO.Directory]::CreateDirectory($p); Put (Join-Path $p 'inner.txt'); Invoke-F2F @('--quiet','--',$p); Assert (Exists (Join-Path $d '目录 😺~\目录 😺\inner.txt')) 'Wrap directory'
    $d=New-Case 'Each'; $a=Join-Path $d '相同™.txt'; $b=Join-Path $d '相同™.mkv'; Put $a; Put $b; Invoke-F2F @('--quiet','--mode','each','--',$a,$b); Assert ((Exists (Join-Path $d '相同™\相同™.txt')) -and (Exists (Join-Path $d '相同™\相同™.mkv'))) 'Same stem grouping'
    $d=New-Case 'Extensions'; $a=Join-Path $d 'a.MKV'; $b=Join-Path $d 'b.mkv'; $c=Join-Path $d 'no-ext'; Put $a; Put $b; Put $c; Invoke-F2F @('--quiet','--mode','ext','--',$a,$b,$c); Assert ((Exists (Join-Path $d 'MKV\a.MKV')) -and (Exists (Join-Path $d 'MKV\b.mkv')) -and (Exists (Join-Path $d 'No extension\no-ext'))) 'Extension grouping'
    $d=New-Case 'Custom'; $a=Join-Path $d '一.txt'; $b=Join-Path $d '二'; Put $a; [void][IO.Directory]::CreateDirectory($b); Put (Join-Path $b 'nested.txt'); Invoke-F2F @('--quiet','--mode','custom','合并™ 😺','--',$a,$b); Assert ((Exists (Join-Path $d '合并™ 😺\一.txt')) -and (Exists (Join-Path $d '合并™ 😺\二\nested.txt'))) 'Custom mixed selection'
    $d=New-Case 'Date'; $a=Join-Path $d 'a.txt'; $b=Join-Path $d 'b.txt'; Put $a; Put $b; Invoke-F2F @('--quiet','--mode','date','yyyy-MM-dd_HH-mm-ss','--',$a,$b); $folders=@(Get-ChildItem -LiteralPath $d -Directory); Assert (($folders.Count -eq 1) -and ($folders[0].Name -match '^\d{4}-\d{2}-\d{2}_\d{2}-\d{2}-\d{2}$') -and (Exists (Join-Path $folders[0].FullName 'a.txt'))) 'Date grouping'
    $d=New-Case 'Collision'; $a=Join-Path $d 'x.txt'; $b=Join-Path $d 'y.txt'; Put $a 'source'; Put $b 'second'; [void][IO.Directory]::CreateDirectory((Join-Path $d 'out')); $existing=Join-Path $d 'out\x.txt'; Put $existing 'original'; Invoke-F2F @('--quiet','--mode','custom','out','--',$a,$b) 1; Assert ((Exists $a) -and (Exists $b) -and ([IO.File]::ReadAllText($existing) -eq 'original') -and -not (Exists (Join-Path $d 'out\y.txt'))) 'Collision preflight: all unchanged'
    foreach($invalid in @('..','a/b','CON','LPT¹','a.','a ')){Invoke-F2F @('--quiet','--mode','custom',$invalid,'--',$a,$b) 1; Assert ((Exists $a) -and (Exists $b)) "Reject invalid folder name: $invalid"}
    $d2=New-Case 'Mixed roots'; $c=Join-Path $d2 'other.txt'; Put $c; Invoke-F2F @('--quiet','--mode','each','--',$a,$c) 1; Assert ((Exists $a) -and (Exists $c)) 'Reject different parent folders'
    $d=New-Case 'Selected destination'; $a=Join-Path $d 'file.txt'; $b=Join-Path $d 'dest'; Put $a; [void][IO.Directory]::CreateDirectory($b); Invoke-F2F @('--quiet','--mode','custom','dest','--',$a,$b) 1; Assert (Exists $a) 'Reject selected destination'
    $d=New-Case 'Many files'; $files=@(); 1..100 | ForEach-Object {$p=Join-Path $d ('file_{0:000}.txt' -f $_);Put $p;$files+=$p}; $sw=[Diagnostics.Stopwatch]::StartNew(); Invoke-F2F (@('--quiet','--mode','ext','--')+$files);$sw.Stop(); Assert (@(Get-ChildItem -LiteralPath (Join-Path $d 'txt') -File).Count -eq 100) '100 file batch'; Write-Host "100 file batch wall time: $($sw.ElapsedMilliseconds) ms (includes process startup)"
    if($Shell){
        $key='HKCU:\Software\Classes\AllFilesystemObjects\shell\Files2FolderNext'
        if(Test-Path -LiteralPath $key){throw 'Unregister existing Files2FolderNext before optional shell test.'}
        Invoke-F2F @('-s')
        try {
            Assert (Test-Path -LiteralPath $key) 'Shell registration'
            $serverKey='HKCU:\Software\Classes\CLSID\{A7FC457A-9421-4E20-97DA-BCE923F38021}\LocalServer32'
            $serverReg=Get-Item -LiteralPath $serverKey
            Assert ($serverReg.GetValue('') -ceq ('"' + $Exe + '"')) 'LocalServer32: quoted EXE only, COM appends -Embedding'
            Assert ($serverReg.GetValue('ServerExecutable') -ceq $Exe) 'ServerExecutable: unquoted absolute path'
            $registeredIcon=(Get-ItemProperty -LiteralPath $key -Name Icon).Icon
            Assert ($registeredIcon -ceq ('"' + $Exe + '",0')) 'Shell menu icon registration'
            # A legacy registration produced two embedding switches. The server must enter its
            # message loop instead of treating either switch as a filesystem path.
            # This is a process smoke check; the real COM activation below tests actual movement.
            $psi=New-Object Diagnostics.ProcessStartInfo
            $psi.FileName=$Exe; $psi.UseShellExecute=$false
            $psi.Arguments='--embedding -Embedding'
            $legacy=[Diagnostics.Process]::Start($psi)
            try {
                # The server's idle timeout is 30 seconds before any requests.
                $deadline=[DateTime]::UtcNow.AddSeconds(40)
                while(-not $legacy.HasExited -and [DateTime]::UtcNow -lt $deadline){
                    $legacy.Refresh()
                    if($legacy.MainWindowHandle -ne [IntPtr]::Zero){throw 'Unexpected dialog during duplicate COM startup'}
                    Start-Sleep -Milliseconds 200
                }
                Assert ($legacy.HasExited -and $legacy.ExitCode -eq 0) 'Duplicate embedding switches: clean idle exit'
            } finally {if(-not $legacy.HasExited){$legacy.Kill();$legacy.WaitForExit()};$legacy.Dispose()}
            $d=New-Case 'Shell COM'; $name='右键™ 😺.txt'; $p=Join-Path $d $name;Put $p
            $shellApp=New-Object -ComObject Shell.Application; $ns=$shellApp.NameSpace($d); $item=$ns.ParseName($name); if($null -eq $item){throw 'Shell item not found'}
            $item.InvokeVerb('Files2FolderNext'); $dest=Join-Path $d '右键™ 😺\右键™ 😺.txt'; $until=[DateTime]::UtcNow.AddSeconds(15);while(-not (Exists $dest) -and [DateTime]::UtcNow -lt $until){Start-Sleep -Milliseconds 100}; Assert ((Exists $dest) -and -not (Exists $p)) 'COM shell invocation'
        } finally {Invoke-F2F @('-su')}
        Assert (-not (Test-Path -LiteralPath $key)) 'Shell unregistration'
    }
    Write-Host "All $passed checks passed."
} finally {Remove-Item -LiteralPath $root -Recurse -Force}
