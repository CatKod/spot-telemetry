# Kích hoạt IDF v5.5.3 cho shell hiện tại.
# Cách dùng:  . .\tools\idf-env.ps1
#
# Vì sao không gọi export.ps1: script đó dò môi trường Python bằng
# `detect_python.sh` và trên máy này nó chọn nhầm `idf5.5_py3.15_env` (không
# tồn tại) trong khi môi trường thật của IDF 5.5.3 là `idf5.5_py3.11_env`.
# Hệ quả là `idf.py` không có trong PATH. Ở đây lấy đúng danh sách tool do
# `idf_tools.py export` sinh ra rồi tự set, nên không phụ thuộc vào bước dò.

$IdfPath  = "D:\ProgramData\Espressif\frameworks\esp-idf-v5.5.3"
$IdfTools = "D:\ProgramData\Espressif"
$IdfPyEnv = "$IdfTools\python_env\idf5.5_py3.11_env"

if (-not (Test-Path $IdfPath)) {
    throw "Khong thay ESP-IDF tai $IdfPath"
}
if (-not (Test-Path "$IdfPyEnv\Scripts\python.exe")) {
    throw "Khong thay moi truong Python cua IDF tai $IdfPyEnv"
}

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
