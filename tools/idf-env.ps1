# Kích hoạt IDF v5.5.3 trong shell hiện tại.
# Cách dùng:  . .\tools\idf-env.ps1
#
# Đặt tên file có dấu chấm ở đầu để khi dot-source thì biến/biến môi trường
# dính vào session hiện tại thay vì một scope con.

$IdfPath = "D:\ProgramData\Espressif\frameworks\esp-idf-v5.5.3"
$IdfTools = "D:\ProgramData\Espressif"

if (-not (Test-Path $IdfPath)) {
    throw "Khong thay ESP-IDF tai $IdfPath"
}

$env:IDF_PATH = $IdfPath
$env:IDF_TOOLS_PATH = $IdfTools

# export.ps1 cua IDF dat PATH cho python, xtensa/riscv toolchain, cmake, ninja.
& "$IdfPath\export.ps1"
