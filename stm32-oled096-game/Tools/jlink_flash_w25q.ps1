# =============================================================================
# J-Link OB 一键烧录游戏镜像到 W25Qxx（配合 STM32 设置页 SWD->W25Q 开关）
# 用法：
#   1. 先在 STM32 屏幕上进入 SETTINGS -> 打开 SWD->W25Q（屏幕显示 READY）
#   2. 运行本脚本：
#      powershell -ExecutionPolicy Bypass -File .\Tools\jlink_flash_w25q.ps1
#   3. 也可指定单个 .gpkg 与起始地址：
#      powershell -ExecutionPolicy Bypass -File .\Tools\jlink_flash_w25q.ps1 -File .\BuildGames\pkgs\00_Game.gpkg -BaseAddr 0x1000
# =============================================================================

param(
    [string]$File = "",
    [uint32]$BaseAddr = 0,
    [string]$JLinkExe = "C:\Program Files (x86)\SEGGER\JLink_V490\JLink.exe"
)

$ErrorActionPreference = "Stop"
$RootDir = Split-Path -Parent $PSScriptRoot
if ([string]::IsNullOrWhiteSpace($File)) {
    $File = Join-Path $RootDir "BuildGames\w25q64_games.bin"
}
if (-not (Test-Path $JLinkExe)) { throw "未找到 JLink.exe: $JLinkExe" }
if (-not (Test-Path $File))     { throw "未找到待烧录文件: $File" }

$MBOX_ADDR  = 0x20001000
$DATA_ADDR  = 0x20001020
$CHUNK_SIZE = 8192

$TmpDir = Join-Path $env:TEMP "stm32_w25q_swd"
New-Item -ItemType Directory -Force -Path $TmpDir | Out-Null
$CmdFile   = Join-Path $TmpDir "cmd.jlink"
$ChunkFile = Join-Path $TmpDir "chunk.bin"

function Invoke-JLink([string[]]$Lines) {
    $all = @("device STM32F103C8", "si 1", "speed 4000") + $Lines + @("qc")
    [System.IO.File]::WriteAllLines($CmdFile, $all, [System.Text.Encoding]::ASCII)
    $out = & $JLinkExe -CommanderScript $CmdFile 2>&1
    return ($out -join "`n")
}

function Read-Mailbox {
    $txt = Invoke-JLink @("mem32 0x20001000, 8")
    $m1 = [regex]::Match($txt, "20001000\s*=\s*([0-9A-Fa-f]{8})\s+([0-9A-Fa-f]{8})\s+([0-9A-Fa-f]{8})\s+([0-9A-Fa-f]{8})")
    $m2 = [regex]::Match($txt, "20001010\s*=\s*([0-9A-Fa-f]{8})\s+([0-9A-Fa-f]{8})\s+([0-9A-Fa-f]{8})\s+([0-9A-Fa-f]{8})")
    if (-not $m1.Success -or -not $m2.Success) {
        return $null
    }
    return @{
        Magic      = [Convert]::ToUInt32($m1.Groups[1].Value, 16)
        Cmd        = [Convert]::ToUInt32($m1.Groups[2].Value, 16)
        Status     = [Convert]::ToUInt32($m1.Groups[3].Value, 16)
        FlashAddr  = [Convert]::ToUInt32($m1.Groups[4].Value, 16)
        DataLen    = [Convert]::ToUInt32($m2.Groups[1].Value, 16)
        TotalBytes = [Convert]::ToUInt32($m2.Groups[2].Value, 16)
        DoneBytes  = [Convert]::ToUInt32($m2.Groups[3].Value, 16)
        FlashCap   = [Convert]::ToUInt32($m2.Groups[4].Value, 16)
    }
}

Write-Output "Connecting to STM32 via J-Link OB..."
$mb = Read-Mailbox
if ($null -eq $mb -or $mb.Magic -ne 0x53574431) {
    Write-Error "STM32 未处于 SWD->W25Q 烧录模式！请先在 STM32 屏幕上进入 SETTINGS -> 打开 SWD->W25Q（确认屏幕显示 READY）后再运行本脚本。"
    exit 1
}

$Data = [System.IO.File]::ReadAllBytes($File)
$TotalLen = $Data.Length
if (($BaseAddr + $TotalLen) -gt $mb.FlashCap) {
    throw ("文件大小 ({0} B) 超出检测到的 W25Qxx 容量 ({1} KB)!" -f ($BaseAddr + $TotalLen), ($mb.FlashCap / 1024))
}

Write-Output ("W25Qxx Ready! Capacity = {0} KB, File = {1} ({2} KB), BaseAddr = 0x{3:X6}" -f ($mb.FlashCap / 1024), (Split-Path -Leaf $File), [Math]::Ceiling($TotalLen / 1024), $BaseAddr)

if ($BaseAddr -eq 0) {
    Write-Output "Clearing previous games in W25Qxx..."
    $null = Invoke-JLink @("w4 0x20001004, 0x00000003", "sleep 200")
    $clrOk = $false
    for ($retry = 0; $retry -lt 60; $retry++) {
        $st = Read-Mailbox
        if ($null -ne $st -and $st.Cmd -eq 0) {
            if ($st.Status -eq 2) { $clrOk = $true; break }
            else { throw "清空旧游戏失败 (status=$($st.Status))" }
        }
        Start-Sleep -Milliseconds 80
    }
    if (-not $clrOk) { throw "清空旧游戏超时！" }
}

# 跳过第 0 扇区 (0x000000~0x000FFF)，保留 W25Qxx 中的系统设置不被覆盖
$Offset = 0
if ($BaseAddr -eq 0 -and $TotalLen -gt 4096) {
    $Offset = 4096
}
$WriteTotal = $TotalLen - $Offset
while ($Offset -lt $TotalLen) {
    $Len = [Math]::Min($CHUNK_SIZE, $TotalLen - $Offset)
    $Chunk = New-Object byte[] $Len
    [Array]::Copy($Data, $Offset, $Chunk, 0, $Len)
    [System.IO.File]::WriteAllBytes($ChunkFile, $Chunk)

    $TargetAddr = $BaseAddr + $Offset
    $null = Invoke-JLink @(
        ("loadbin {0}, 0x{1:X8}" -f $ChunkFile, $DATA_ADDR),
        ("w4 0x2000100C, 0x{0:X8}" -f $TargetAddr),
        ("w4 0x20001010, 0x{0:X8}" -f $Len),
        ("w4 0x20001014, 0x{0:X8}" -f $WriteTotal),
        "w4 0x20001004, 0x00000001",
        "sleep 120"
    )

    # 等待 STM32 完成当前 8KB 擦除与写入
    $ok = $false
    for ($retry = 0; $retry -lt 25; $retry++) {
        $st = Read-Mailbox
        if ($null -ne $st -and $st.Cmd -eq 0) {
            if ($st.Status -eq 2) {
                $ok = $true
                break
            } else {
                throw ("W25Qxx 写入失败 @ 0x{0:X6} (status={1})" -f $TargetAddr, $st.Status)
            }
        }
        Start-Sleep -Milliseconds 60
    }
    if (-not $ok) {
        throw ("等待 STM32 写入超时 @ 0x{0:X6}" -f $TargetAddr)
    }

    $Offset += $Len
    $pct = [int](($Offset * 100) / $TotalLen)
    Write-Output ("  [{0,3}%] Written {1,4} / {2,4} KB (addr 0x{3:X6})" -f $pct, [int]($Offset / 1024), [int]([Math]::Ceiling($TotalLen / 1024)), $TargetAddr)
}

# 发送完成指令，STM32 自动退出烧录模式、关闭开关并重新扫描游戏列表
$null = Invoke-JLink @("w4 0x20001004, 0x00000002")
Remove-Item -Recurse -Force $TmpDir -ErrorAction SilentlyContinue
Write-Output ""
Write-Output "SUCCESS! 全部数据已写入 W25Qxx，STM32 已自动退出烧录模式并刷新游戏列表。"
