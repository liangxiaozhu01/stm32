# ==============================================================================
# STM32 + W25Qxx 游戏管理器 (芯片优先: 读取芯片 -> 更新 / 删除 / 新增安装)
# ==============================================================================
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
[System.Windows.Forms.Application]::EnableVisualStyles()

$RootDir = Split-Path -Parent $PSScriptRoot
$ObjDir  = Join-Path $RootDir "BuildGames\obj"
$PkgDir  = Join-Path $RootDir "BuildGames\pkgs"

$Armcc    = "D:\apps\keilmdk514\ARM\ARMCC\Bin\armcc.exe"
$Armlink  = "D:\apps\keilmdk514\ARM\ARMCC\Bin\armlink.exe"
$Fromelf  = "D:\apps\keilmdk514\ARM\ARMCC\Bin\fromelf.exe"
$JLinkExe = "C:\Program Files (x86)\SEGGER\JLink_V490\JLink.exe"

$GAME_PKG_MAGIC        = [uint32]0x454D4147
$GAME_PKG_VERSION      = [uint16]1
$GAME_FLAG_SRAM_NATIVE = [uint16]0
$GAME_FLAG_FLASH_SLOT  = [uint16]2
$GAME_STORE_BASE       = 0x001000
$GAME_UNIT_SIZE        = 4096
$HEADER_SIZE           = 256
$TITLE_STRIDE          = 12
$TITLE_H               = 12
$CHUNK_SIZE            = 8192
$DATA_ADDR             = 0x20001020

$CN12 = @{
    "绝" = @(0x044, 0x3C4, 0x222, 0x119, 0x7E7, 0x4A4, 0x4A2, 0x7EF, 0x020, 0x42C, 0x423, 0x7C0)
    "地" = @(0x084, 0x084, 0x6A4, 0x5A4, 0x4EF, 0x4B4, 0x4A4, 0x6A4, 0x0A4, 0x42C, 0x423, 0x7C0)
    "求" = @(0x120, 0x220, 0x7FF, 0x020, 0x262, 0x164, 0x0B0, 0x0A8, 0x124, 0x223, 0x420, 0x030)
    "生" = @(0x020, 0x024, 0x024, 0x3FC, 0x022, 0x021, 0x020, 0x1FC, 0x020, 0x020, 0x020, 0x7FF)
    "雷" = @(0x3FE, 0x020, 0x7FF, 0x5AD, 0x020, 0x3AE, 0x000, 0x3FE, 0x222, 0x3FE, 0x222, 0x3FE)
    "电" = @(0x010, 0x010, 0x1FF, 0x111, 0x111, 0x1FF, 0x111, 0x111, 0x1FF, 0x411, 0x410, 0x7E0)
    "战" = @(0x284, 0x484, 0x09C, 0x784, 0x0E4, 0x29F, 0x291, 0x291, 0x111, 0x59F, 0x641, 0x420)
    "机" = @(0x004, 0x1E4, 0x124, 0x12F, 0x124, 0x12E, 0x136, 0x125, 0x124, 0x524, 0x514, 0x60C)
    "迷" = @(0x082, 0x494, 0x2A0, 0x080, 0x7F7, 0x084, 0x1C4, 0x2A4, 0x494, 0x084, 0x08A, 0x7F1)
    "宫" = @(0x020, 0x7FF, 0x401, 0x1FC, 0x104, 0x104, 0x1FC, 0x000, 0x3FE, 0x202, 0x202, 0x3FE)
    "坦" = @(0x002, 0x3F2, 0x212, 0x212, 0x3F7, 0x212, 0x212, 0x212, 0x3F2, 0x006, 0x003, 0x7F8)
    "克" = @(0x020, 0x020, 0x7FF, 0x020, 0x3FE, 0x202, 0x202, 0x3FE, 0x088, 0x088, 0x484, 0x703)
    "大" = @(0x020, 0x020, 0x020, 0x020, 0x7FF, 0x020, 0x050, 0x050, 0x088, 0x088, 0x104, 0x603)
    "推" = @(0x144, 0x244, 0x7E4, 0x12F, 0x134, 0x7E4, 0x12C, 0x127, 0x7E4, 0x124, 0x124, 0x7E6)
    "箱" = @(0x042, 0x7DE, 0x129, 0x004, 0x7E4, 0x43F, 0x7E4, 0x42E, 0x7F5, 0x424, 0x7E4, 0x424)
    "子" = @(0x000, 0x1FC, 0x080, 0x040, 0x020, 0x020, 0x7FF, 0x020, 0x020, 0x020, 0x020, 0x038)
    "扫" = @(0x004, 0x7E4, 0x404, 0x41F, 0x404, 0x7C4, 0x41C, 0x407, 0x404, 0x404, 0x7E4, 0x406)
    "黄" = @(0x088, 0x3FE, 0x088, 0x7FF, 0x020, 0x3FE, 0x222, 0x3FE, 0x222, 0x3FE, 0x104, 0x202)
    "金" = @(0x020, 0x050, 0x088, 0x104, 0x6FB, 0x020, 0x020, 0x3FE, 0x020, 0x124, 0x0A8, 0x7FF)
    "矿" = @(0x080, 0x10F, 0x7E4, 0x024, 0x022, 0x02E, 0x02B, 0x02A, 0x02A, 0x02E, 0x02A, 0x010)
    "工" = @(0x000, 0x3FE, 0x020, 0x020, 0x020, 0x020, 0x020, 0x020, 0x020, 0x020, 0x020, 0x7FF)
    "跳" = @(0x14F, 0x149, 0x559, 0x36F, 0x144, 0x144, 0x36D, 0x555, 0x145, 0x54D, 0x523, 0x610)
    "蹦" = @(0x497, 0x7F5, 0x005, 0x777, 0x554, 0x77C, 0x555, 0x775, 0x55D, 0x553, 0x6E8, 0x000)
    "一" = @(0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x7FF, 0x000, 0x000, 0x000, 0x000, 0x000)
    "五" = @(0x000, 0x3FF, 0x010, 0x010, 0x010, 0x1FE, 0x108, 0x108, 0x108, 0x104, 0x104, 0x7FF)
    "棋" = @(0x224, 0x224, 0x7F4, 0x22F, 0x3E4, 0x226, 0x3EE, 0x225, 0x7F4, 0x004, 0x224, 0x414)
    "华" = @(0x048, 0x248, 0x144, 0x0C6, 0x475, 0x444, 0x784, 0x020, 0x7FF, 0x020, 0x020, 0x020)
    "容" = @(0x020, 0x7FF, 0x489, 0x124, 0x050, 0x18C, 0x603, 0x1FC, 0x104, 0x104, 0x1FC, 0x104)
    "道" = @(0x222, 0x7F4, 0x040, 0x7F0, 0x417, 0x7F4, 0x414, 0x7F4, 0x414, 0x7F4, 0x00A, 0x7F1)
    "井" = @(0x088, 0x088, 0x088, 0x3FE, 0x088, 0x088, 0x088, 0x7FF, 0x088, 0x088, 0x084, 0x082)
    "字" = @(0x010, 0x020, 0x7FF, 0x401, 0x000, 0x1FC, 0x080, 0x040, 0x7FF, 0x020, 0x020, 0x038)
    "台" = @(0x010, 0x008, 0x104, 0x202, 0x7FF, 0x400, 0x3FE, 0x202, 0x202, 0x202, 0x3FE, 0x202)
    "球" = @(0x280, 0x48F, 0x084, 0x7F4, 0x084, 0x1AF, 0x5C4, 0x2C4, 0x2A4, 0x49C, 0x083, 0x0C0)
    "铁" = @(0x082, 0x082, 0x0AE, 0x3E1, 0x097, 0x082, 0x7F2, 0x08F, 0x142, 0x14A, 0x226, 0x412)
    "跑" = @(0x040, 0x04F, 0x7E9, 0x419, 0x5EF, 0x524, 0x524, 0x5ED, 0x625, 0x025, 0x42D, 0x7C3)
    "酷" = @(0x100, 0x15F, 0x7C4, 0x13F, 0x115, 0x7F5, 0x01B, 0x7D1, 0x45F, 0x451, 0x7DF, 0x451)
    "打" = @(0x004, 0x7E4, 0x104, 0x11F, 0x104, 0x104, 0x11C, 0x107, 0x104, 0x104, 0x104, 0x1C6)
    "砖" = @(0x080, 0x08F, 0x3F4, 0x044, 0x042, 0x7FE, 0x02B, 0x3EA, 0x20A, 0x16E, 0x18A, 0x200)
    "块" = @(0x042, 0x042, 0x3F2, 0x247, 0x242, 0x242, 0x7FA, 0x042, 0x0A6, 0x0A3, 0x110, 0x608)
    "天" = @(0x000, 0x3FE, 0x020, 0x020, 0x020, 0x7FF, 0x020, 0x050, 0x050, 0x088, 0x104, 0x603)
    "超" = @(0x008, 0x7C8, 0x49E, 0x488, 0x648, 0x03F, 0x7C8, 0x44A, 0x47A, 0x7CA, 0x00E, 0x7F9)
    "级" = @(0x004, 0x3F4, 0x222, 0x229, 0x127, 0x724, 0x422, 0x46F, 0x2A0, 0x11C, 0x293, 0x448)
    "马" = @(0x1FE, 0x100, 0x104, 0x104, 0x104, 0x7FC, 0x400, 0x400, 0x5FF, 0x400, 0x400, 0x380)
    "里" = @(0x3FE, 0x222, 0x222, 0x3FE, 0x222, 0x222, 0x3FE, 0x020, 0x3FE, 0x020, 0x020, 0x7FF)
    "奥" = @(0x010, 0x3FE, 0x222, 0x2AA, 0x3FE, 0x222, 0x2AA, 0x202, 0x020, 0x7FF, 0x088, 0x707)
    "魂" = @(0x040, 0x3F7, 0x290, 0x3F0, 0x257, 0x3F2, 0x142, 0x121, 0x2E5, 0x3D7, 0x454, 0x788)
    "斗" = @(0x080, 0x088, 0x090, 0x0A0, 0x082, 0x084, 0x088, 0x780, 0x0FF, 0x080, 0x080, 0x080)
    "罗" = @(0x7FE, 0x492, 0x492, 0x7FE, 0x008, 0x008, 0x3F8, 0x204, 0x10A, 0x0D0, 0x030, 0x00F)
    "几" = @(0x000, 0x0FC, 0x084, 0x084, 0x084, 0x084, 0x084, 0x084, 0x084, 0x484, 0x482, 0x701)
    "何" = @(0x004, 0x7F4, 0x202, 0x202, 0x2F3, 0x292, 0x292, 0x292, 0x2F2, 0x212, 0x202, 0x382)
    "冲" = @(0x080, 0x081, 0x7F2, 0x490, 0x490, 0x490, 0x490, 0x7F4, 0x492, 0x081, 0x080, 0x080)
    "刺" = @(0x408, 0x408, 0x57F, 0x508, 0x57F, 0x549, 0x549, 0x569, 0x51C, 0x42A, 0x449, 0x608)
    "元" = @(0x000, 0x3FE, 0x000, 0x000, 0x000, 0x7FF, 0x088, 0x088, 0x088, 0x484, 0x482, 0x701)
    "气" = @(0x008, 0x7FC, 0x002, 0x3F9, 0x000, 0x1FE, 0x100, 0x100, 0x100, 0x900, 0xA00, 0xC00)
    "骑" = @(0x080, 0x3E7, 0x144, 0x225, 0x7F5, 0x205, 0x2EF, 0x2A8, 0x2AC, 0x2EB, 0x228, 0x306)
    "士" = @(0x020, 0x020, 0x020, 0x020, 0x7FF, 0x020, 0x020, 0x020, 0x020, 0x020, 0x020, 0x3FE)
    "荒" = @(0x7FF, 0x124, 0x040, 0x7FF, 0x004, 0x3FC, 0x000, 0x124, 0x124, 0x522, 0x621, 0x000)
    "野" = @(0x7DF, 0x415, 0x29F, 0x115, 0x7DF, 0x504, 0x11F, 0x104, 0x11C, 0x107, 0x1C0, 0x000)
    "吃" = @(0x027, 0x7E5, 0x015, 0x00D, 0x3F5, 0x205, 0x185, 0x067, 0x415, 0x410, 0x7E0, 0x000)
    "鸡" = @(0x3EF, 0x228, 0x2A9, 0x32A, 0x02A, 0x7E4, 0x404, 0x40A, 0x5FA, 0x409, 0x300, 0x000)
    "霆" = @(0x020, 0x7FF, 0x4A9, 0x200, 0x1EE, 0x088, 0x3E4, 0x089, 0x3EA, 0x004, 0x7FB, 0x000)
    "空" = @(0x020, 0x7FF, 0x489, 0x104, 0x202, 0x000, 0x3FE, 0x020, 0x020, 0x020, 0x7FF, 0x000)
    "寻" = @(0x200, 0x3FC, 0x200, 0x3FE, 0x100, 0x7FF, 0x100, 0x104, 0x108, 0x108, 0x1C0, 0x000)
    "宝" = @(0x020, 0x7FF, 0x401, 0x000, 0x3FE, 0x020, 0x020, 0x3FE, 0x0A0, 0x120, 0x7FF, 0x000)
    "轨" = @(0x044, 0x05F, 0x1E2, 0x145, 0x145, 0x15F, 0x144, 0x15C, 0x527, 0x524, 0x614, 0x000)
    "极" = @(0x3F4, 0x224, 0x22F, 0x124, 0x726, 0x42E, 0x465, 0x2A4, 0x114, 0x294, 0x44C, 0x000)
    "速" = @(0x7FA, 0x040, 0x3F8, 0x24B, 0x24A, 0x3FA, 0x0E2, 0x152, 0x24A, 0x042, 0x7FD, 0x000)
    "麻" = @(0x040, 0x7FE, 0x112, 0x112, 0x7FE, 0x112, 0x3BA, 0x556, 0x112, 0x112, 0x111, 0x000)
    "瓜" = @(0x0FE, 0x092, 0x092, 0x092, 0x092, 0x092, 0x112, 0x152, 0x292, 0x2D2, 0x4B1, 0x000)
    "丛" = @(0x088, 0x088, 0x088, 0x148, 0x154, 0x154, 0x222, 0x222, 0x411, 0x000, 0x7FF, 0x000)
    "林" = @(0x088, 0x088, 0x7DF, 0x088, 0x1CC, 0x1DC, 0x2AA, 0x2AA, 0x499, 0x088, 0x088, 0x000)
    "突" = @(0x020, 0x7FF, 0x489, 0x505, 0x0A0, 0x120, 0x7FF, 0x050, 0x088, 0x104, 0x603, 0x000)
    "击" = @(0x020, 0x3FE, 0x020, 0x020, 0x7FF, 0x020, 0x222, 0x222, 0x222, 0x3FE, 0x200, 0x000)
    "方" = @(0x020, 0x7FF, 0x008, 0x008, 0x3F8, 0x208, 0x208, 0x204, 0x204, 0x202, 0x1C1, 0x000)
    "忍" = @(0x220, 0x224, 0x224, 0x212, 0x1C8, 0x006, 0x020, 0x24A, 0x44A, 0x509, 0x1F0, 0x000)
    "者" = @(0x220, 0x1FE, 0x0A0, 0x7FF, 0x010, 0x3FC, 0x207, 0x3FC, 0x204, 0x3FC, 0x204, 0x000)
    "太" = @(0x020, 0x020, 0x7FF, 0x020, 0x050, 0x050, 0x048, 0x088, 0x094, 0x122, 0x601, 0x000)
    "像" = @(0x1F4, 0x10A, 0x3FE, 0x24B, 0x3FA, 0x022, 0x25A, 0x1A2, 0x2DA, 0x4A2, 0x0DA, 0x000)
    "素" = @(0x7FF, 0x020, 0x3FE, 0x020, 0x7FF, 0x088, 0x07C, 0x110, 0x3FE, 0x124, 0x232, 0x000)
    "跃" = @(0x600, 0x1DE, 0x112, 0x112, 0x11E, 0xFC8, 0x118, 0x10A, 0x28A, 0x29A, 0x446, 0x820)
    "小" = @(0x040, 0x040, 0x040, 0x040, 0x248, 0x448, 0x444, 0x844, 0x842, 0x040, 0x040, 0x070)
}

$ASCII5X7 = @{
    "0" = @(0x3E, 0x51, 0x49, 0x45, 0x3E)
    "1" = @(0x00, 0x42, 0x7F, 0x40, 0x00)
    "2" = @(0x42, 0x61, 0x51, 0x49, 0x46)
    "3" = @(0x21, 0x41, 0x45, 0x4B, 0x31)
    "4" = @(0x18, 0x14, 0x12, 0x7F, 0x10)
    "8" = @(0x36, 0x49, 0x49, 0x49, 0x36)
    "D" = @(0x7F, 0x41, 0x41, 0x22, 0x1C)
    " " = @(0x00, 0x00, 0x00, 0x00, 0x00)
}

$Games = @(
    @("Game.c",        "Game_Init",        "Game_Loop",        "Survival", "荒野求生"),
    @("StarJet.c",     "StarJet_Init",     "StarJet_Loop",     "StarJet",  "太空战机"),
    @("Maze3D.c",      "Maze3D_Init",      "Maze3D_Loop",      "3D Maze",  "3D迷宫"),
    @("Tank.c",        "Tank_Init",        "Tank_Loop",        "Tank",     "坦克"),
    @("Sokoban.c",     "Sokoban_Init",     "Sokoban_Loop",     "Sokoban",  "推箱子"),
    @("Minesweeper.c", "Minesweeper_Init", "Minesweeper_Loop", "Mines",    "扫雷"),
    @("Game1024.c",    "Game1024_Init",    "Game1024_Loop",    "1024",     "1024"),
    @("Miner.c",       "Miner_Init",       "Miner_Loop",       "Miner",    "寻宝矿工"),
    @("JumpJump.c",    "JumpJump_Init",    "JumpJump_Loop",    "JumpJump", "蹦一蹦"),
    @("Gomoku.c",      "Gomoku_Init",      "Gomoku_Loop",      "Gomoku",   "五子棋"),
    @("Klotski.c",     "Klotski_Init",     "Klotski_Loop",     "Klotski",  "华容道"),
    @("Maze2D.c",      "Maze2D_Init",      "Maze2D_Loop",      "Maze2D",   "迷宫"),
    @("TicTacToe.c",   "TicTacToe_Init",   "TicTacToe_Loop",   "TicTacToe","井字棋"),
    @("Billiards.c",   "Billiards_Init",   "Billiards_Loop",   "Billiards","台球"),
    @("RailRun.c",     "RailRun_Init",     "RailRun_Loop",     "RailRun",  "跑酷"),
    @("BrickHit.c",    "BrickHit_Init",    "BrickHit_Loop",    "BrickHit", "打砖块"),
    @("Parkour.c",     "Parkour_Init",     "Parkour_Loop",     "Parkour",  "极速酷跑"),
    @("PixJump.c",     "PixJump_Init",     "PixJump_Loop",     "LilMagua", "小小麻瓜"),
    @("Commando.c",    "Commando_Init",    "Commando_Loop",    "Commando", "丛林突击"),
    @("CubeDash.c",    "CubeDash_Init",    "CubeDash_Loop",    "CubeDash", "方块冲刺"),
    @("PixNinja.c",    "PixNinja_Init",    "PixNinja_Loop",    "PixNinja", "像素忍者")
)

# ================= 运行时芯片状态 =================
$script:ChipReadOk   = $false
$script:ChipJedecId  = 0
$script:ChipCapBytes = 0
$script:ChipUsedKB   = 0
$script:ChipGames    = @{}   # key = asciiName -> @{ Sector; SectorsUsed; Flags; CodeSize; Crc; Name }

# ================= 辅助计算 =================
function Get-Crc32([byte[]]$data) {
    [uint64]$crc = 0xFFFFFFFFL
    [uint64]$poly = 0xEDB88320L
    foreach ($b in $data) {
        $crc = $crc -bxor [uint64]$b
        for ($bit = 0; $bit -lt 8; $bit++) {
            if (($crc -band 1L) -ne 0L) { $crc = ($crc -shr 1) -bxor $poly }
            else { $crc = $crc -shr 1 }
        }
    }
    return [uint32](($crc -bxor 0xFFFFFFFFL) -band 0xFFFFFFFFL)
}

function Render-TitleBitmap([string]$title) {
    $bmp = New-Object byte[] ($TITLE_STRIDE * $TITLE_H)
    $cx = 0
    foreach ($ch in $title.ToCharArray()) {
        $s = [string]$ch
        if ($CN12.ContainsKey($s)) {
            $glyph = $CN12[$s]
            for ($r = 0; $r -lt 12; $r++) {
                $bits = $glyph[$r]
                for ($c = 0; $c -lt 12; $c++) {
                    if ((($bits -shr $c) -band 1) -ne 0) {
                        $px = $cx + $c
                        if ($px -lt 96) {
                            $idx = $r * $TITLE_STRIDE + ($px -shr 3)
                            $bmp[$idx] = [byte]($bmp[$idx] -bor (1 -shl ($px -band 7)))
                        }
                    }
                }
            }
            $cx += 13
        } elseif ($ASCII5X7.ContainsKey($s)) {
            $cols = $ASCII5X7[$s]
            for ($c = 0; $c -lt 5; $c++) {
                $colBits = $cols[$c]
                for ($r = 0; $r -lt 7; $r++) {
                    if ((($colBits -shr $r) -band 1) -ne 0) {
                        $px = $cx + $c; $py = $r + 3
                        if ($px -lt 96 -and $py -lt 12) {
                            $idx = $py * $TITLE_STRIDE + ($px -shr 3)
                            $bmp[$idx] = [byte]($bmp[$idx] -bor (1 -shl ($px -band 7)))
                        }
                    }
                }
            }
            $cx += 6
        }
    }
    if ($cx -gt 96) { $cx = 96 }
    return @{ Width = [byte]$cx; Height = [byte]$TITLE_H; Bytes = $bmp }
}

function Run-SilentProcess([string]$FilePath, [string[]]$ArgList) {
    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = $FilePath
    $psi.Arguments = ($ArgList | ForEach-Object { if ($_ -match '\s') { '"' + $_ + '"' } else { $_ } }) -join ' '
    $psi.UseShellExecute = $false
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    $psi.CreateNoWindow = $true
    $p = New-Object System.Diagnostics.Process
    $p.StartInfo = $psi
    [void]$p.Start()
    $out = $p.StandardOutput.ReadToEnd()
    $err = $p.StandardError.ReadToEnd()
    $p.WaitForExit()
    return @{ Code = $p.ExitCode; Output = ($out + "`r`n" + $err).Trim() }
}

# ================= J-Link OB 通信核心 =================
function Invoke-JLinkCmd([string[]]$Lines) {
    $tmpDir = Join-Path $env:TEMP "stm32_w25q_swd"
    New-Item -ItemType Directory -Force -Path $tmpDir | Out-Null
    $cmdFile = Join-Path $tmpDir "cmd.jlink"
    $all = @("device STM32F103C8", "si 1", "speed 4000") + $Lines + @("qc")
    [System.IO.File]::WriteAllLines($cmdFile, $all, [System.Text.Encoding]::ASCII)
    $r = Run-SilentProcess $JLinkExe @("-CommanderScript", $cmdFile)
    return $r.Output
}

function Read-SwdMailbox {
    $txt = Invoke-JLinkCmd @("mem32 0x20001000, 8")
    $m1 = [regex]::Match($txt, "20001000\s*=\s*([0-9A-Fa-f]{8})\s+([0-9A-Fa-f]{8})\s+([0-9A-Fa-f]{8})\s+([0-9A-Fa-f]{8})")
    $m2 = [regex]::Match($txt, "20001010\s*=\s*([0-9A-Fa-f]{8})\s+([0-9A-Fa-f]{8})\s+([0-9A-Fa-f]{8})\s+([0-9A-Fa-f]{8})")
    if (-not $m1.Success -or -not $m2.Success) { return $null }
    return @{
        Magic    = [Convert]::ToUInt32($m1.Groups[1].Value, 16)
        Cmd      = [Convert]::ToUInt32($m1.Groups[2].Value, 16)
        Status   = [Convert]::ToUInt32($m1.Groups[3].Value, 16)
        DataLen  = [Convert]::ToUInt32($m2.Groups[1].Value, 16)
        FlashCap = [Convert]::ToUInt32($m2.Groups[4].Value, 16)
    }
}

function Wait-SwdCmdDone([int]$MaxRetries = 50, [int]$SleepMs = 60) {
    for ($retry = 0; $retry -lt $MaxRetries; $retry++) {
        $st = Read-SwdMailbox
        if ($null -ne $st -and $st.Cmd -eq 0) {
            return $st
        }
        Start-Sleep -Milliseconds $SleepMs
    }
    return $null
}

function Ensure-BridgeReady {
    if (-not (Test-Path $JLinkExe)) {
        Write-Log "错误: 未找到 JLink.exe ($JLinkExe)"
        return $null
    }
    $mb = Read-SwdMailbox
    if ($null -eq $mb -or $mb.Magic -ne 0x53574431) {
        Write-Log "提示: 请先在板子 SETTINGS -> SWD->W25Q 开启传输模式！"
        [System.Windows.Forms.MessageBox]::Show("请先在板子上进入 SETTINGS -> 开启 SWD->W25Q:ON 模式，再点击操作。", "W25Qxx 游戏管理器", "OK", "Warning") | Out-Null
        return $null
    }
    return $mb
}

# ================= 编译单款游戏 -> .gpkg 字节数组 =================
function Build-SingleGamePkg([int]$idx) {
    New-Item -ItemType Directory -Force -Path $ObjDir, $PkgDir | Out-Null
    $IncFlags = @(
        "-I$(Join-Path $RootDir 'Start')",
        "-I$(Join-Path $RootDir 'User')",
        "-I$(Join-Path $RootDir 'Games')",
        "-I$(Join-Path $RootDir 'Library')",
        "-I$(Join-Path $RootDir 'Hardware')",
        "-I$(Join-Path $RootDir 'System')"
    )
    $CommonCFlags = @("--cpu=Cortex-M3", "--thumb", "-c", "-O2", "--split_sections", "-DSTM32F10X_MD", "-DUSE_STDPERIPH_DRIVER") + $IncFlags
    $EntrySrc = Join-Path $RootDir "GamesSDK\game_entry.c"
    $SctRam   = Join-Path $RootDir "GamesSDK\game_ram.sct"
    $SctFlash = Join-Path $RootDir "GamesSDK\game_flash.sct"

    $srcName   = $Games[$idx][0]
    $initFn    = $Games[$idx][1]
    $loopFn    = $Games[$idx][2]
    $asciiName = $Games[$idx][3]
    $cnTitle   = $Games[$idx][4]
    $base      = [System.IO.Path]::GetFileNameWithoutExtension($srcName)

    $srcPath  = Join-Path $RootDir "Games\$srcName"
    $gameObj  = Join-Path $ObjDir "${base}.o"
    $entryObj = Join-Path $ObjDir "${base}_entry.o"
    $axfPath  = Join-Path $ObjDir "${base}.axf"
    $binPath  = Join-Path $ObjDir "${base}_bin"
    $pkgPath  = Join-Path $PkgDir ("{0:D2}_{1}.gpkg" -f $idx, $base)

    $r = Run-SilentProcess $Armcc ($CommonCFlags + @($srcPath, "-o", $gameObj))
    if ($r.Code -ne 0) { Write-Log "编译失败 ($srcName): $($r.Output)"; return $null }

    $r = Run-SilentProcess $Armcc ($CommonCFlags + @("-DGAME_INIT=$initFn", "-DGAME_LOOP=$loopFn", $EntrySrc, "-o", $entryObj))
    if ($r.Code -ne 0) { Write-Log "入口编译失败 ($base): $($r.Output)"; return $null }

    $pkgFlags = $GAME_FLAG_SRAM_NATIVE
    $r = Run-SilentProcess $Armlink @("--cpu=Cortex-M3", "--diag_suppress=L6314W", "--scatter=$SctRam", "--entry=GameApp_Entry", "--remove", $entryObj, $gameObj, "-o", $axfPath)
    if ($r.Code -ne 0) {
        $pkgFlags = $GAME_FLAG_FLASH_SLOT
        $r = Run-SilentProcess $Armlink @("--cpu=Cortex-M3", "--diag_suppress=L6314W", "--scatter=$SctFlash", "--entry=GameApp_Entry", "--remove", $entryObj, $gameObj, "-o", $axfPath)
        if ($r.Code -ne 0) { Write-Log "链接失败 ($base): $($r.Output)"; return $null }
    }

    if (Test-Path $binPath) { Remove-Item -Recurse -Force $binPath }
    $r = Run-SilentProcess $Fromelf @("--bin", "--output=$binPath", $axfPath)
    if ($r.Code -ne 0) { Write-Log "Fromelf 失败 ($base): $($r.Output)"; return $null }

    if ($pkgFlags -eq $GAME_FLAG_SRAM_NATIVE) {
        $codeBytes = [System.IO.File]::ReadAllBytes($binPath)
        $rwBytes   = New-Object byte[] 0
    } else {
        $codeBinPath = Join-Path $binPath "ER_CODE"
        $rwBinPath   = Join-Path $binPath "ER_RW"
        $codeBytes = if (Test-Path $codeBinPath) { [System.IO.File]::ReadAllBytes($codeBinPath) } else { [System.IO.File]::ReadAllBytes($binPath) }
        $rwBytes   = if (Test-Path $rwBinPath)   { [System.IO.File]::ReadAllBytes($rwBinPath) }   else { New-Object byte[] 0 }
    }

    $crc = Get-Crc32 $codeBytes
    $titleInfo = Render-TitleBitmap $cnTitle
    $codeOffset = [uint32]$HEADER_SIZE
    $rwOffset   = [uint32]($HEADER_SIZE + $codeBytes.Length)
    $assetOff   = [uint32]($rwOffset + $rwBytes.Length)

    $ms = New-Object System.IO.MemoryStream
    $bw = New-Object System.IO.BinaryWriter($ms)
    $bw.Write([uint32]$GAME_PKG_MAGIC)
    $bw.Write([uint16]$GAME_PKG_VERSION)
    $bw.Write([uint16]$pkgFlags)
    $bw.Write($codeOffset)
    $bw.Write([uint32]$codeBytes.Length)
    $bw.Write([uint32]$crc)
    $bw.Write($assetOff)
    $bw.Write([uint32]0)

    $nameBytes = New-Object byte[] 16
    $encName = [System.Text.Encoding]::ASCII.GetBytes($asciiName)
    [Array]::Copy($encName, 0, $nameBytes, 0, [Math]::Min(15, $encName.Length))
    $bw.Write($nameBytes)

    $bw.Write([byte]$titleInfo.Width)
    $bw.Write([byte]$titleInfo.Height)
    $bw.Write([byte]0)
    $bw.Write([byte]0)
    $bw.Write($titleInfo.Bytes)
    $bw.Write($rwOffset)
    $bw.Write([uint32]$rwBytes.Length)
    $bw.Write((New-Object byte[] 56))
    $bw.Flush()

    $headerBytes = $ms.ToArray()
    $pkgBytes = New-Object byte[] ($HEADER_SIZE + $codeBytes.Length + $rwBytes.Length)
    [Array]::Copy($headerBytes, 0, $pkgBytes, 0, $HEADER_SIZE)
    [Array]::Copy($codeBytes, 0, $pkgBytes, $codeOffset, $codeBytes.Length)
    if ($rwBytes.Length -gt 0) { [Array]::Copy($rwBytes, 0, $pkgBytes, $rwOffset, $rwBytes.Length) }
    [System.IO.File]::WriteAllBytes($pkgPath, $pkgBytes)

    $sectors = [int][Math]::Ceiling($pkgBytes.Length / $GAME_UNIT_SIZE)
    if ($sectors -lt 1) { $sectors = 1 }
    return @{ Bytes = $pkgBytes; Sectors = $sectors; Crc = $crc; Flags = $pkgFlags; CodeSize = $codeBytes.Length }
}

function Get-LocalPkgInfo([int]$idx) {
    $base = [System.IO.Path]::GetFileNameWithoutExtension($Games[$idx][0])
    $pkgPath = Join-Path $PkgDir ("{0:D2}_{1}.gpkg" -f $idx, $base)
    if (-not (Test-Path $pkgPath)) { return $null }
    $b = [System.IO.File]::ReadAllBytes($pkgPath)
    if ($b.Length -lt 24) { return $null }
    if ([BitConverter]::ToUInt32($b, 0) -ne $GAME_PKG_MAGIC) { return $null }
    return @{
        Flags    = [BitConverter]::ToUInt16($b, 6)
        CodeSize = [BitConverter]::ToUInt32($b, 12)
        Crc      = [BitConverter]::ToUInt32($b, 16)
        Sectors  = [int][Math]::Ceiling($b.Length / $GAME_UNIT_SIZE)
    }
}

# ================= 写入/擦除芯片指定扇区 =================
function Reset-SwdProgress([uint32]$totalBytes) {
    $null = Invoke-JLinkCmd @(
        ("w4 0x20001014, 0x{0:X8}" -f $totalBytes),
        "w4 0x20001018, 0x00000000"
    )
}

function Write-PkgToSector([int]$startSec, [byte[]]$pkgBytes, [uint32]$batchTotalBytes = 0) {
    if ($startSec -lt 1) {
        Write-Log "保护拦截: 禁止向 Sec 0 (系统设置区 0x000000) 写入游戏！"
        return $false
    }
    $tmpDir = Join-Path $env:TEMP "stm32_w25q_swd"
    New-Item -ItemType Directory -Force -Path $tmpDir | Out-Null
    $chunkFile = Join-Path $tmpDir "chunk.bin"

    $alignedLen = [int]([Math]::Ceiling($pkgBytes.Length / $GAME_UNIT_SIZE) * $GAME_UNIT_SIZE)
    if ($batchTotalBytes -eq 0) { $batchTotalBytes = [uint32]$alignedLen }
    $padded = New-Object byte[] $alignedLen
    for ($i = 0; $i -lt $alignedLen; $i++) { $padded[$i] = 0xFF }
    [Array]::Copy($pkgBytes, 0, $padded, 0, $pkgBytes.Length)

    $baseAddr = $startSec * $GAME_UNIT_SIZE
    $off = 0
    while ($off -lt $alignedLen) {
        $len = [Math]::Min($CHUNK_SIZE, $alignedLen - $off)
        $chunk = New-Object byte[] $len
        [Array]::Copy($padded, $off, $chunk, 0, $len)
        [System.IO.File]::WriteAllBytes($chunkFile, $chunk)

        $null = Invoke-JLinkCmd @(
            ("loadbin {0}, 0x{1:X8}" -f $chunkFile, $DATA_ADDR),
            ("w4 0x2000100C, 0x{0:X8}" -f ($baseAddr + $off)),
            ("w4 0x20001010, 0x{0:X8}" -f $len),
            ("w4 0x20001014, 0x{0:X8}" -f $batchTotalBytes),
            "w4 0x20001004, 0x00000001",
            "sleep 120"
        )
        $st = Wait-SwdCmdDone 30 60
        if ($null -eq $st -or $st.Status -ne 2) {
            Write-Log ("写入失败 @ Sec {0} (0x{1:X6})" -f $startSec, ($baseAddr + $off))
            return $false
        }
        $off += $len
    }
    return $true
}

function Erase-ChipSectors([int]$startSec, [int]$secCount) {
    if ($startSec -lt 1) {
        Write-Log "保护拦截: 禁止擦除 Sec 0 (系统设置区 0x000000)！"
        return $false
    }
    $addr = $startSec * $GAME_UNIT_SIZE
    $len  = $secCount * $GAME_UNIT_SIZE
    $null = Invoke-JLinkCmd @(
        ("w4 0x2000100C, 0x{0:X8}" -f $addr),
        ("w4 0x20001010, 0x{0:X8}" -f $len),
        "w4 0x20001004, 0x00000005",
        "sleep 150"
    )
    $st = Wait-SwdCmdDone 40 60
    return ($null -ne $st -and $st.Status -eq 2)
}

function Find-FreeSectorBlock([int]$needSec, [hashtable]$occupiedMap, [int]$maxSec) {
    $run = 0; $start = 1
    for ($s = 1; $s -lt $maxSec; $s++) {
        if (-not $occupiedMap.ContainsKey($s)) {
            if ($run -eq 0) { $start = $s }
            $run++
            if ($run -ge $needSec) { return $start }
        } else {
            $run = 0
        }
    }
    return -1
}

function Build-OccupiedMap {
    $occ = @{ 0 = $true }   # Sec 0 (0x000000~0x000FFF) 保留给系统设置，禁止游戏占用
    foreach ($g in $script:ChipGames.Values) {
        for ($k = 0; $k -lt $g.SectorsUsed; $k++) {
            $occ[$g.Sector + $k] = $true
        }
    }
    return $occ
}

# ================= 构建 WinForms 界面 =================
$form = New-Object System.Windows.Forms.Form
$form.Text = "STM32 + W25Qxx 游戏管理器 (读取 / 更新 / 删除 / 新增安装)"
$form.Size = New-Object System.Drawing.Size(860, 620)
$form.StartPosition = "CenterScreen"
$form.Font = New-Object System.Drawing.Font("Microsoft YaHei UI", 9.5)

$lblChip = New-Object System.Windows.Forms.Label
$lblChip.Text = "芯片状态: 尚未读取 (请先在板子 SETTINGS -> 开启 SWD->W25Q，再点右侧「读取芯片游戏」)"
$lblChip.Location = New-Object System.Drawing.Point(14, 14)
$lblChip.Size = New-Object System.Drawing.Size(650, 26)
$lblChip.Font = New-Object System.Drawing.Font("Microsoft YaHei UI", 9.5, [System.Drawing.FontStyle]::Bold)
$lblChip.ForeColor = [System.Drawing.Color]::DarkBlue
$form.Controls.Add($lblChip)

$btnRead = New-Object System.Windows.Forms.Button
$btnRead.Text = "① 读取芯片游戏"
$btnRead.Location = New-Object System.Drawing.Point(675, 10)
$btnRead.Size = New-Object System.Drawing.Size(155, 32)
$btnRead.BackColor = [System.Drawing.Color]::FromArgb(0, 120, 215)
$btnRead.ForeColor = [System.Drawing.Color]::White
$btnRead.FlatStyle = "Flat"
$form.Controls.Add($btnRead)

# 游戏列表 (ListView)
$lvGames = New-Object System.Windows.Forms.ListView
$lvGames.Location = New-Object System.Drawing.Point(14, 48)
$lvGames.Size = New-Object System.Drawing.Size(816, 310)
$lvGames.View = [System.Windows.Forms.View]::Details
$lvGames.CheckBoxes = $true
$lvGames.FullRowSelect = $true
$lvGames.GridLines = $true
[void]$lvGames.Columns.Add("游戏名称", 220)
[void]$lvGames.Columns.Add("芯片状态", 145)
[void]$lvGames.Columns.Add("扇区 / 占用", 140)
[void]$lvGames.Columns.Add("模式", 110)
[void]$lvGames.Columns.Add("代码大小 / CRC", 180)
$form.Controls.Add($lvGames)

# 第一排核心操作按钮: 更新 / 删除 / 新增安装 / 清空芯片 / 退出SWD
$btnUpdate = New-Object System.Windows.Forms.Button
$btnUpdate.Text = "② 更新选中游戏"
$btnUpdate.Location = New-Object System.Drawing.Point(14, 368)
$btnUpdate.Size = New-Object System.Drawing.Size(150, 34)
$btnUpdate.BackColor = [System.Drawing.Color]::FromArgb(16, 137, 62)
$btnUpdate.ForeColor = [System.Drawing.Color]::White
$btnUpdate.FlatStyle = "Flat"
$form.Controls.Add($btnUpdate)

$btnInstall = New-Object System.Windows.Forms.Button
$btnInstall.Text = "③ 新增安装选中"
$btnInstall.Location = New-Object System.Drawing.Point(174, 368)
$btnInstall.Size = New-Object System.Drawing.Size(150, 34)
$btnInstall.BackColor = [System.Drawing.Color]::FromArgb(0, 102, 204)
$btnInstall.ForeColor = [System.Drawing.Color]::White
$btnInstall.FlatStyle = "Flat"
$form.Controls.Add($btnInstall)

$btnDelete = New-Object System.Windows.Forms.Button
$btnDelete.Text = "④ 删除选中游戏"
$btnDelete.Location = New-Object System.Drawing.Point(334, 368)
$btnDelete.Size = New-Object System.Drawing.Size(150, 34)
$btnDelete.BackColor = [System.Drawing.Color]::FromArgb(200, 45, 45)
$btnDelete.ForeColor = [System.Drawing.Color]::White
$btnDelete.FlatStyle = "Flat"
$form.Controls.Add($btnDelete)

$btnClearAll = New-Object System.Windows.Forms.Button
$btnClearAll.Text = "清空芯片全部游戏"
$btnClearAll.Location = New-Object System.Drawing.Point(494, 368)
$btnClearAll.Size = New-Object System.Drawing.Size(150, 34)
$form.Controls.Add($btnClearAll)

$btnFinish = New-Object System.Windows.Forms.Button
$btnFinish.Text = "完成并退出板子SWD"
$btnFinish.Location = New-Object System.Drawing.Point(654, 368)
$btnFinish.Size = New-Object System.Drawing.Size(176, 34)
$form.Controls.Add($btnFinish)

# 第二排快捷勾选按钮
$btnSelUpd  = New-Object System.Windows.Forms.Button; $btnSelUpd.Text = "勾选可更新";  $btnSelUpd.Location = New-Object System.Drawing.Point(14, 410);  $btnSelUpd.Size = New-Object System.Drawing.Size(100, 26)
$btnSelInst = New-Object System.Windows.Forms.Button; $btnSelInst.Text = "勾选已安装"; $btnSelInst.Location = New-Object System.Drawing.Point(122, 410); $btnSelInst.Size = New-Object System.Drawing.Size(100, 26)
$btnSelNew  = New-Object System.Windows.Forms.Button; $btnSelNew.Text = "勾选未安装";  $btnSelNew.Location = New-Object System.Drawing.Point(230, 410); $btnSelNew.Size = New-Object System.Drawing.Size(100, 26)
$btnSelNone = New-Object System.Windows.Forms.Button; $btnSelNone.Text = "全部取消";   $btnSelNone.Location = New-Object System.Drawing.Point(338, 410); $btnSelNone.Size = New-Object System.Drawing.Size(90, 26)
$form.Controls.AddRange(@($btnSelUpd, $btnSelInst, $btnSelNew, $btnSelNone))

$prgBar = New-Object System.Windows.Forms.ProgressBar
$prgBar.Location = New-Object System.Drawing.Point(438, 412)
$prgBar.Size = New-Object System.Drawing.Size(392, 22)
$form.Controls.Add($prgBar)

# 日志区
$txtLog = New-Object System.Windows.Forms.TextBox
$txtLog.Location = New-Object System.Drawing.Point(14, 444)
$txtLog.Size = New-Object System.Drawing.Size(816, 126)
$txtLog.Multiline = $true
$txtLog.ScrollBars = "Vertical"
$txtLog.ReadOnly = $true
$txtLog.Font = New-Object System.Drawing.Font("Consolas", 9)
$form.Controls.Add($txtLog)

function Write-Log([string]$msg) {
    $ts = (Get-Date).ToString("HH:mm:ss")
    $txtLog.AppendText("[$ts] $msg`r`n")
    [System.Windows.Forms.Application]::DoEvents()
}

function Set-ButtonsEnabled([bool]$en) {
    foreach ($b in @($btnRead, $btnUpdate, $btnInstall, $btnDelete, $btnClearAll, $btnFinish)) {
        $b.Enabled = $en
    }
    [System.Windows.Forms.Application]::DoEvents()
}

# ================= 刷新游戏列表 UI =================
function Refresh-GameList {
    $lvGames.BeginUpdate()
    $lvGames.Items.Clear()
    $seen = @{}

    for ($i = 0; $i -lt $Games.Count; $i++) {
        $ascii = $Games[$i][3]
        $cn    = $Games[$i][4]
        $seen[$ascii] = $true
        $local = Get-LocalPkgInfo $i

        $it = New-Object System.Windows.Forms.ListViewItem(("{0:D2}. {1} ({2})" -f ($i + 1), $cn, $ascii))
        $it.Tag = @{ LocalIdx = $i; Ascii = $ascii; Installed = $false }

        if ($script:ChipReadOk -and $script:ChipGames.ContainsKey($ascii)) {
            $cg = $script:ChipGames[$ascii]
            $it.Tag.Installed = $true
            $it.Tag.ChipInfo = $cg

            $stText = "已安装"
            $it.ForeColor = [System.Drawing.Color]::DarkGreen
            if ($null -ne $local -and $local.Crc -ne $cg.Crc) {
                $stText = "可更新 (本地较新)"
                $it.ForeColor = [System.Drawing.Color]::DarkOrange
            } elseif ($null -ne $local) {
                $stText = "已安装 (最新)"
            }
            $modeTxt = if (($cg.Flags -band $GAME_FLAG_FLASH_SLOT) -ne 0) { "FLASH加速" } else { "SRAM 72M" }
            [void]$it.SubItems.Add($stText)
            [void]$it.SubItems.Add(("Sec {0:D3} ({1}KB)" -f $cg.Sector, ($cg.SectorsUsed * 4)))
            [void]$it.SubItems.Add($modeTxt)
            [void]$it.SubItems.Add(("{0}B / 0x{1:X8}" -f $cg.CodeSize, $cg.Crc))
        } else {
            $it.ForeColor = [System.Drawing.Color]::Gray
            [void]$it.SubItems.Add($(if ($script:ChipReadOk) { "未安装" } else { "未读取芯片" }))
            [void]$it.SubItems.Add("-")
            if ($null -ne $local) {
                $modeTxt = if (($local.Flags -band $GAME_FLAG_FLASH_SLOT) -ne 0) { "FLASH加速" } else { "SRAM 72M" }
                [void]$it.SubItems.Add($modeTxt)
                [void]$it.SubItems.Add(("本地 {0}B" -f $local.CodeSize))
            } else {
                [void]$it.SubItems.Add("待编译")
                [void]$it.SubItems.Add("-")
            }
        }
        [void]$lvGames.Items.Add($it)
    }

    # 芯片上存在但本地列表没有的游戏 (也允许用户删除!)
    if ($script:ChipReadOk) {
        foreach ($kv in $script:ChipGames.GetEnumerator()) {
            if (-not $seen.ContainsKey($kv.Key)) {
                $cg = $kv.Value
                $it = New-Object System.Windows.Forms.ListViewItem(("[芯片] {0}" -f $cg.Name))
                $it.Tag = @{ LocalIdx = -1; Ascii = $cg.Name; Installed = $true; ChipInfo = $cg }
                $it.ForeColor = [System.Drawing.Color]::Purple
                $modeTxt = if (($cg.Flags -band $GAME_FLAG_FLASH_SLOT) -ne 0) { "FLASH加速" } else { "SRAM 72M" }
                [void]$it.SubItems.Add("仅芯片上有")
                [void]$it.SubItems.Add(("Sec {0:D3} ({1}KB)" -f $cg.Sector, ($cg.SectorsUsed * 4)))
                [void]$it.SubItems.Add($modeTxt)
                [void]$it.SubItems.Add(("{0}B / 0x{1:X8}" -f $cg.CodeSize, $cg.Crc))
                [void]$lvGames.Items.Add($it)
            }
        }
    }
    $lvGames.EndUpdate()
}

# ================= 核心功能 1: 读取芯片内部游戏 =================
function Do-ReadChip {
    $mb = Ensure-BridgeReady
    if ($null -eq $mb) { return $false }

    Write-Log "=== 正在读取 W25Qxx 芯片内已安装的游戏... ==="
    $null = Invoke-JLinkCmd @("w4 0x20001004, 0x00000004", "sleep 180")
    $st = Wait-SwdCmdDone 40 60
    if ($null -eq $st -or $st.Status -ne 2 -or $st.DataLen -lt 16) {
        Write-Log "错误: 读取芯片目录失败！(请确认 MCU 已烧录最新主控固件)"
        return $false
    }

    $tmpDir = Join-Path $env:TEMP "stm32_w25q_swd"
    New-Item -ItemType Directory -Force -Path $tmpDir | Out-Null
    $dirBin = Join-Path $tmpDir "chip_dir.bin"
    $null = Invoke-JLinkCmd @(("savebin {0}, 0x{1:X8}, 0x{2:X}" -f $dirBin, $DATA_ADDR, $st.DataLen))
    if (-not (Test-Path $dirBin)) {
        Write-Log "错误: 无法从 MCU 读回目录数据！"
        return $false
    }

    $buf = [System.IO.File]::ReadAllBytes($dirBin)
    $script:ChipJedecId  = [BitConverter]::ToUInt32($buf, 0)
    $script:ChipCapBytes = [BitConverter]::ToUInt32($buf, 4)
    $usedBytes           = [BitConverter]::ToUInt32($buf, 8)
    $cnt                 = [BitConverter]::ToUInt32($buf, 12)
    $script:ChipUsedKB   = [int]($usedBytes / 1024)
    $script:ChipGames    = @{}

    for ($i = 0; $i -lt $cnt; $i++) {
        $off = 16 + $i * 32
        if ($off + 32 -gt $buf.Length) { break }
        $sec      = [BitConverter]::ToUInt16($buf, $off + 0)
        $secUsed  = [BitConverter]::ToUInt16($buf, $off + 2)
        $flags    = [BitConverter]::ToUInt16($buf, $off + 4)
        $codeSize = [BitConverter]::ToUInt32($buf, $off + 8)
        $crc      = [BitConverter]::ToUInt32($buf, $off + 12)
        $nameRaw  = [System.Text.Encoding]::ASCII.GetString($buf, $off + 16, 16)
        $name     = ($nameRaw -split "`0")[0].Trim()
        if ($name -ne "") {
            $script:ChipGames[$name] = @{
                Sector      = $sec
                SectorsUsed = $secUsed
                Flags       = $flags
                CodeSize    = $codeSize
                Crc         = $crc
                Name        = $name
            }
        }
    }

    $script:ChipReadOk = $true
    $capKB = [int]($script:ChipCapBytes / 1024)
    $freeKB = [Math]::Max(0, $capKB - $script:ChipUsedKB)
    $lblChip.Text = ("芯片就绪: ID=0x{0:X6} | 容量 {1}KB | 已装 {2} 款 | 已用 {3}KB / 剩余 {4}KB" -f $script:ChipJedecId, $capKB, $cnt, $script:ChipUsedKB, $freeKB)
    Write-Log ("读取完成: 共发现 {0} 款已安装游戏 (已用 {1}KB / 总容量 {2}KB)" -f $cnt, $script:ChipUsedKB, $capKB)
    Refresh-GameList
    return $true
}

# ================= 按钮事件绑定 =================
$btnRead.Add_Click({
    Set-ButtonsEnabled $false
    $prgBar.Value = 20
    [void](Do-ReadChip)
    $prgBar.Value = 100
    Set-ButtonsEnabled $true
})

$btnUpdate.Add_Click({
    if (-not $script:ChipReadOk) {
        [System.Windows.Forms.MessageBox]::Show("请先点击「① 读取芯片游戏」！", "提示", "OK", "Information") | Out-Null
        return
    }
    $targets = @()
    foreach ($it in $lvGames.CheckedItems) {
        if ($it.Tag.Installed -and $it.Tag.LocalIdx -ge 0) { $targets += $it.Tag }
    }
    if ($targets.Count -eq 0) {
        [System.Windows.Forms.MessageBox]::Show("请先勾选要更新的「已安装」游戏！", "提示", "OK", "Information") | Out-Null
        return
    }
    if ($null -eq (Ensure-BridgeReady)) { return }

    Set-ButtonsEnabled $false
    $prgBar.Value = 0
    $maxSec = [int]($script:ChipCapBytes / $GAME_UNIT_SIZE)
    $occ = Build-OccupiedMap

    # 先批量编译，统计本次总传输字节数，确保板子 OLED 进度显示准确
    $built = @()
    [uint32]$batchTotalBytes = 0
    foreach ($t in $targets) {
        Write-Log ("正在编译最新包: {0} ..." -f $t.Ascii)
        $pkg = Build-SingleGamePkg $t.LocalIdx
        if ($null -ne $pkg) {
            $built += @{ Target = $t; Pkg = $pkg }
            $batchTotalBytes += [uint32]($pkg.Sectors * $GAME_UNIT_SIZE)
        }
    }

    if ($built.Count -gt 0) {
        Reset-SwdProgress $batchTotalBytes
        $done = 0
        foreach ($item in $built) {
            $t   = $item.Target
            $pkg = $item.Pkg
            $cg  = $t.ChipInfo

            if ($pkg.Sectors -le $cg.SectorsUsed) {
                # 原地覆盖更新 (若新包更小，擦除多余尾部扇区)
                Write-Log ("  原地更新 {0} @ Sec {1} ({2}x4K)..." -f $t.Ascii, $cg.Sector, $pkg.Sectors)
                if (Write-PkgToSector $cg.Sector $pkg.Bytes $batchTotalBytes) {
                    if ($pkg.Sectors -lt $cg.SectorsUsed) {
                        [void](Erase-ChipSectors ($cg.Sector + $pkg.Sectors) ($cg.SectorsUsed - $pkg.Sectors))
                    }
                    Write-Log ("  更新成功: {0}" -f $t.Ascii)
                }
            } else {
                # 新包变大: 先擦旧位置，再分配新连续空闲扇区写入
                Write-Log ("  体积增大({0}->{1}扇区), 重新分配空间更新 {2}..." -f $cg.SectorsUsed, $pkg.Sectors, $t.Ascii)
                if (Erase-ChipSectors $cg.Sector $cg.SectorsUsed) {
                    for ($k = 0; $k -lt $cg.SectorsUsed; $k++) { $occ.Remove($cg.Sector + $k) }
                    $newSec = Find-FreeSectorBlock $pkg.Sectors $occ $maxSec
                    if ($newSec -gt 0 -and (Write-PkgToSector $newSec $pkg.Bytes $batchTotalBytes)) {
                        for ($k = 0; $k -lt $pkg.Sectors; $k++) { $occ[$newSec + $k] = $true }
                        Write-Log ("  更新成功: {0} @ 新位置 Sec {1}" -f $t.Ascii, $newSec)
                    } else {
                        Write-Log ("  错误: 芯片空间不足或写入失败 ({0})" -f $t.Ascii)
                    }
                }
            }
            $done++
            $prgBar.Value = [int](($done * 100) / $built.Count)
        }
    }

    [void](Do-ReadChip)
    Set-ButtonsEnabled $true
})

$btnInstall.Add_Click({
    if (-not $script:ChipReadOk) {
        [System.Windows.Forms.MessageBox]::Show("请先点击「① 读取芯片游戏」！", "提示", "OK", "Information") | Out-Null
        return
    }
    $targets = @()
    foreach ($it in $lvGames.CheckedItems) {
        if (-not $it.Tag.Installed -and $it.Tag.LocalIdx -ge 0) { $targets += $it.Tag }
    }
    if ($targets.Count -eq 0) {
        [System.Windows.Forms.MessageBox]::Show("请先勾选要新增安装的「未安装」游戏！", "提示", "OK", "Information") | Out-Null
        return
    }
    if ($null -eq (Ensure-BridgeReady)) { return }

    Set-ButtonsEnabled $false
    $prgBar.Value = 0
    $maxSec = [int]($script:ChipCapBytes / $GAME_UNIT_SIZE)
    $occ = Build-OccupiedMap

    # 先批量编译，统计本次总传输字节数，确保板子 OLED 进度显示准确
    $built = @()
    [uint32]$batchTotalBytes = 0
    foreach ($t in $targets) {
        Write-Log ("正在编译新增游戏: {0} ..." -f $t.Ascii)
        $pkg = Build-SingleGamePkg $t.LocalIdx
        if ($null -ne $pkg) {
            $built += @{ Target = $t; Pkg = $pkg }
            $batchTotalBytes += [uint32]($pkg.Sectors * $GAME_UNIT_SIZE)
        }
    }

    if ($built.Count -gt 0) {
        Reset-SwdProgress $batchTotalBytes
        $done = 0
        foreach ($item in $built) {
            $t   = $item.Target
            $pkg = $item.Pkg

            $freeSec = Find-FreeSectorBlock $pkg.Sectors $occ $maxSec
            if ($freeSec -lt 0) {
                Write-Log ("  错误: 芯片剩余空间不足，无法安装 {0}" -f $t.Ascii)
                continue
            }
            Write-Log ("  写入 {0} -> 空闲扇区 Sec {1} ({2}x4K)..." -f $t.Ascii, $freeSec, $pkg.Sectors)
            if (Write-PkgToSector $freeSec $pkg.Bytes $batchTotalBytes) {
                for ($k = 0; $k -lt $pkg.Sectors; $k++) { $occ[$freeSec + $k] = $true }
                Write-Log ("  安装成功: {0}" -f $t.Ascii)
            }
            $done++
            $prgBar.Value = [int](($done * 100) / $built.Count)
        }
    }

    [void](Do-ReadChip)
    Set-ButtonsEnabled $true
})

$btnDelete.Add_Click({
    if (-not $script:ChipReadOk) {
        [System.Windows.Forms.MessageBox]::Show("请先点击「① 读取芯片游戏」！", "提示", "OK", "Information") | Out-Null
        return
    }
    $targets = @()
    foreach ($it in $lvGames.CheckedItems) {
        if ($it.Tag.Installed) { $targets += $it.Tag }
    }
    if ($targets.Count -eq 0) {
        [System.Windows.Forms.MessageBox]::Show("请先勾选要删除的「已安装」游戏！", "提示", "OK", "Information") | Out-Null
        return
    }
    $ans = [System.Windows.Forms.MessageBox]::Show(("确定从 W25Qxx 芯片中删除选中的 {0} 款游戏吗？" -f $targets.Count), "确认删除", "YesNo", "Question")
    if ($ans -ne "Yes") { return }
    if ($null -eq (Ensure-BridgeReady)) { return }

    Set-ButtonsEnabled $false
    $prgBar.Value = 0
    $done = 0
    foreach ($t in $targets) {
        $cg = $t.ChipInfo
        Write-Log ("正在删除 {0} (Sec {1}, {2}x4K)..." -f $t.Ascii, $cg.Sector, $cg.SectorsUsed)
        if (Erase-ChipSectors $cg.Sector $cg.SectorsUsed) {
            Write-Log ("  删除成功: {0}" -f $t.Ascii)
        } else {
            Write-Log ("  删除失败: {0}" -f $t.Ascii)
        }
        $done++
        $prgBar.Value = [int](($done * 100) / $targets.Count)
    }

    [void](Do-ReadChip)
    Set-ButtonsEnabled $true
})

$btnClearAll.Add_Click({
    $ans = [System.Windows.Forms.MessageBox]::Show("确定清空 W25Qxx 芯片上的全部已安装游戏吗？", "清空芯片", "YesNo", "Warning")
    if ($ans -ne "Yes") { return }
    if ($null -eq (Ensure-BridgeReady)) { return }

    Set-ButtonsEnabled $false
    Write-Log "=== 正在清空 W25Qxx 芯片上的全部游戏... ==="
    $null = Invoke-JLinkCmd @("w4 0x20001004, 0x00000003", "sleep 250")
    $st = Wait-SwdCmdDone 80 80
    if ($null -ne $st -and $st.Status -eq 2) {
        Write-Log "清空完成！"
    } else {
        Write-Log "清空失败或超时！"
    }
    [void](Do-ReadChip)
    Set-ButtonsEnabled $true
})

$btnFinish.Add_Click({
    if ($null -eq (Ensure-BridgeReady)) { return }
    $null = Invoke-JLinkCmd @("w4 0x20001004, 0x00000002")
    Write-Log "已通知板子退出 SWD 传输模式并刷新游戏列表！"
})

$btnSelUpd.Add_Click({
    foreach ($it in $lvGames.Items) { $it.Checked = ($it.SubItems[1].Text -like "可更新*") }
})
$btnSelInst.Add_Click({
    foreach ($it in $lvGames.Items) { $it.Checked = [bool]$it.Tag.Installed }
})
$btnSelNew.Add_Click({
    foreach ($it in $lvGames.Items) { $it.Checked = (-not [bool]$it.Tag.Installed) }
})
$btnSelNone.Add_Click({
    foreach ($it in $lvGames.Items) { $it.Checked = $false }
})

# 初始化界面
Refresh-GameList
Write-Log "欢迎使用 W25Qxx 游戏管理器！请先在板子开启 SETTINGS -> SWD->W25Q，然后点击「① 读取芯片游戏」。"
[void]$form.ShowDialog()
