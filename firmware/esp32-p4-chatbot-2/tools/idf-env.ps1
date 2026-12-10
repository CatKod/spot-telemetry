# ESP-IDF v5.5.3 cho project này. Cách dùng:  . .\tools\idf-env.ps1
#
# Chép từ d:\GitHub\spot-telemetry\tools\idf-env.ps1 để project tự chứa được
# đường dẫn toolchain mà không phụ thuộc shell hiện tại. Không dùng
# C:\Espressif\tools\Microsoft.v6.2-beta1.PowerShell_profile.ps1: đó là v6.2,
# và v6.2 build ra binary không boot được trên board rev 1.0 này.

$IdfPath  = "D:\ProgramData\Espressif\frameworks\esp-idf-v5.5.3"
$IdfTools = "D:\ProgramData\Espressif"
$IdfPyEnv = "$IdfTools\python_env\idf5.5_py3.11_env"

if (-not (Test-Path $IdfPath)) { throw "Khong thay ESP-IDF tai $IdfPath" }
if (-not (Test-Path "$IdfPyEnv\Scripts\python.exe")) { throw "Khong thay Python env cua IDF tai $IdfPyEnv" }

$env:IDF_PATH = $IdfPath
$env:IDF_TOOLS_PATH = $IdfTools
$env:IDF_PYTHON_ENV_PATH = $IdfPyEnv

$toolPaths = @(
    "$IdfTools\tools\riscv32-esp-elf\esp-14.2.0_20251107\riscv32-esp-elf\bin"
    "$IdfTools\tools\riscv32-esp-elf-gdb\16.3_20250913\riscv32-esp-elf-gdb\bin"
    "$IdfTools\tools\xtensa-esp-elf\esp-14.2.0_20251107\xtensa-esp-elf\bin"
    "$IdfTools\tools\xtensa-esp-elf-gdb\16.3_20250913\xtensa-esp-elf-gdb\bin"
    "$IdfTools\tools\cmake\3.30.2\bin"
    "$IdfTools\tools\ninja\1.12.1"
    "$IdfTools\tools\ccache\4.12.1\ccache-4.12.1-windows-x86_64"
    "$IdfTools\tools\esp-rom-elfs\20241011"
    "$IdfTools\tools\openocd-esp32\v0.12.0-esp32-20251215\openocd-esp32\bin"
    "$IdfPyEnv\Scripts"
    "$IdfPath\tools"
) | Where-Object { Test-Path $_ }

$env:PATH = ($toolPaths -join ';') + ';' + $env:PATH
$env:OPENOCD_SCRIPTS = "$IdfTools\tools\openocd-esp32\v0.12.0-esp32-20251215\openocd-esp32\share\openocd\scripts"
$env:ESP_ROM_ELF_DIR = "$IdfTools\tools\esp-rom-elfs\20241011\"
$env:IDF_CCACHE_ENABLE = "1"
$env:CCACHE_DIR = "D:\cache\ccache"
