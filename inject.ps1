param(
    [string]$DllPath = "",
    [string]$ProcessName = "vodka",
    [int]$TargetPid = 0,
    [int]$WaitSeconds = 300,
    [switch]$Silent
)

$ErrorActionPreference = 'SilentlyContinue'

if (-not $DllPath) {
    $candidates = @(
        (Join-Path $PSScriptRoot "pns_unlocker.dll"),
        (Join-Path $PSScriptRoot "build\pns_unlocker.dll")
    )
    foreach ($c in $candidates) {
        if (Test-Path $c) { $DllPath = (Resolve-Path $c).Path; break }
    }
}

if (-not $DllPath -or -not (Test-Path $DllPath)) {
    if (-not $Silent) {
        Write-Host "[ERRO] pns_unlocker.dll nao encontrada! Baixe da aba Releases ou rode build.bat." -ForegroundColor Red
    }
    exit 1
}

$logFile = Join-Path (Split-Path -Parent $DllPath) "pns_unlocker.log"

$createdNew = $false
$mutex = New-Object System.Threading.Mutex($true, "Global\GTA6_VODKA_PNS_INJECTOR_LOCK", [ref]$createdNew)
if (-not $createdNew) {
    if (-not $Silent) { Write-Host "[INFO] O carregador ja esta em execucao." -ForegroundColor Yellow }
    exit 0
}

try {
    $proc = $null
    if ($TargetPid -gt 0) {
        $proc = Get-Process -Id $TargetPid -ErrorAction SilentlyContinue
    } else {
        if (-not $Silent) {
            Write-Host "[INFO] Procurando processo '$ProcessName.exe' (aguardando ate ${WaitSeconds}s)..." -ForegroundColor Cyan
        }
        $deadline = (Get-Date).AddSeconds($WaitSeconds)
        while ((Get-Date) -lt $deadline) {
            $proc = Get-Process -Name $ProcessName -ErrorAction SilentlyContinue | Select-Object -First 1
            if ($proc) { break }
            Start-Sleep -Milliseconds 1000
        }
    }

    if (-not $proc -or $proc.HasExited) {
        if (-not $Silent) { Write-Host "[AVISO] Processo '$ProcessName.exe' nao encontrado dentro do tempo limite." -ForegroundColor Yellow }
        exit 0
    }

    try {
        $age = ((Get-Date) - $proc.StartTime).TotalSeconds
        if ($age -lt 3) {
            Start-Sleep -Milliseconds ([int]((3 - $age) * 1000))
        }
    } catch {}

    $alreadyLoaded = $false
    try {
        $proc.Refresh()
        foreach ($m in $proc.Modules) {
            if ($m.ModuleName -ieq (Split-Path -Leaf $DllPath)) {
                $alreadyLoaded = $true
                break
            }
        }
    } catch {}

    if ($alreadyLoaded) {
        if (-not $Silent) { Write-Host "[OK] Pay 'n' Spray Unlocker ja esta ativo no processo PID=$($proc.Id)." -ForegroundColor Green }
        exit 0
    }

    Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
using System.Text;

public static class NativeDllInjector {
    private const uint PROCESS_CREATE_THREAD = 0x0002;
    private const uint PROCESS_QUERY_INFORMATION = 0x0400;
    private const uint PROCESS_VM_OPERATION = 0x0008;
    private const uint PROCESS_VM_WRITE = 0x0020;
    private const uint PROCESS_VM_READ = 0x0010;
    private const uint MEM_COMMIT = 0x1000;
    private const uint MEM_RESERVE = 0x2000;
    private const uint MEM_RELEASE = 0x8000;
    private const uint PAGE_READWRITE = 0x04;

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern IntPtr OpenProcess(uint dwDesiredAccess, bool bInheritHandle, int dwProcessId);

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern IntPtr VirtualAllocEx(IntPtr hProcess, IntPtr lpAddress, UIntPtr dwSize, uint flAllocationType, uint flProtect);

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool WriteProcessMemory(IntPtr hProcess, IntPtr lpBaseAddress, byte[] lpBuffer, UIntPtr nSize, out UIntPtr lpNumberOfBytesWritten);

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool VirtualFreeEx(IntPtr hProcess, IntPtr lpAddress, UIntPtr dwSize, uint dwFreeType);

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern IntPtr GetModuleHandleW(string lpModuleName);

    [DllImport("kernel32.dll", CharSet = CharSet.Ansi, SetLastError = true)]
    private static extern IntPtr GetProcAddress(IntPtr hModule, string lpProcName);

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern IntPtr CreateRemoteThread(IntPtr hProcess, IntPtr lpThreadAttributes, UIntPtr dwStackSize, IntPtr lpStartAddress, IntPtr lpParameter, uint dwCreationFlags, out uint lpThreadId);

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern uint WaitForSingleObject(IntPtr hHandle, uint dwMilliseconds);

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool CloseHandle(IntPtr hObject);

    public static int Inject(int pid, string dllPath) {
        IntPtr hProc = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ, false, pid);
        if (hProc == IntPtr.Zero) return -1;
        try {
            byte[] data = Encoding.Unicode.GetBytes(dllPath + "\0");
            IntPtr remoteMem = VirtualAllocEx(hProc, IntPtr.Zero, (UIntPtr)data.Length, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
            if (remoteMem == IntPtr.Zero) return -2;
            try {
                UIntPtr written;
                if (!WriteProcessMemory(hProc, remoteMem, data, (UIntPtr)data.Length, out written)) return -3;
                IntPtr hKernel = GetModuleHandleW("kernel32.dll");
                IntPtr pLoadLib = GetProcAddress(hKernel, "LoadLibraryW");
                if (pLoadLib == IntPtr.Zero) return -4;
                uint tid;
                IntPtr hThread = CreateRemoteThread(hProc, IntPtr.Zero, UIntPtr.Zero, pLoadLib, remoteMem, 0, out tid);
                if (hThread == IntPtr.Zero) return -5;
                try {
                    WaitForSingleObject(hThread, 10000);
                } finally {
                    CloseHandle(hThread);
                }
                return 0;
            } finally {
                VirtualFreeEx(hProc, remoteMem, UIntPtr.Zero, MEM_RELEASE);
            }
        } finally {
            CloseHandle(hProc);
        }
    }
}
"@

    $rc = [NativeDllInjector]::Inject($proc.Id, $DllPath)
    if ($rc -ne 0) {
        "[$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')] ERROR in injector (PID=$($proc.Id), rc=$rc)" | Add-Content -Path $logFile -Encoding UTF8
        if (-not $Silent) { Write-Host "[ERRO] Falha ao injetar DLL (rc=$rc). Tente rodar como Administrador se o jogo estiver elevado." -ForegroundColor Red }
        exit $rc
    }

    if (-not $Silent) {
        Write-Host "[OK] DLL carregada no processo '$ProcessName.exe' (PID=$($proc.Id))!" -ForegroundColor Green
        Write-Host "[INFO] Log salvo em: $logFile" -ForegroundColor Gray
    }
} finally {
    try { $mutex.ReleaseMutex() } catch {}
    $mutex.Dispose()
}
