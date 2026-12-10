# Flash app + model + bootloader + partition table cho ESP32-P4 qua COM7.
#   .\tools\flash.ps1              # toàn bộ map
#   .\tools\flash.ps1 -App         # chỉ app (giữ model partition)
#
# esptool trong môi trường này (4.12.dev1) dùng GẠCH DƯỚI cho cả subcommand lẫn
# giá trị tham số: write_flash, default_reset, hard_reset, --flash_mode. Bản
# reference viết bằng gạch ngang vì chạy esptool khác phiên bản.
param([switch]$App)

$py   = "D:\ProgramData\Espressif\python_env\idf5.5_py3.11_env\Scripts\python.exe"
$port = if ($env:PORT) { $env:PORT } else { "COM7" }
$baud = if ($env:BAUD) { $env:BAUD } else { "921600" }
$root = Split-Path -Parent $PSScriptRoot

if ($App) {
    & $py -m esptool --chip esp32p4 -p $port -b $baud --before default_reset --after hard_reset `
        write_flash 0x20000 "$root\build\esp32_p4_chatbot_2.bin"
    exit $LASTEXITCODE
}

& $py -m esptool --chip esp32p4 -p $port -b $baud --before default_reset --after hard_reset `
    write_flash --flash_mode dio --flash_size 16MB --flash_freq 80m `
    0x2000  "$root\build\bootloader\bootloader.bin" `
    0x8000  "$root\build\partition_table\partition-table.bin" `
    0x20000 "$root\build\esp32_p4_chatbot_2.bin"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

& $py -m esptool --chip esp32p4 -p $port -b $baud --before default_reset --after no_reset `
    write_flash 0x1A0000 "$root\models\needle2.cact"
exit $LASTEXITCODE
