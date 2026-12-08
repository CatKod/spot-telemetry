# Sets up the ESP-IDF v5.5.3 build environment for PowerShell.
#
# `export.ps1` from the IDF tree fails on this machine because it resolves the
# Python virtualenv from the *default* system Python (3.15) instead of the
# venv that was actually installed (idf5.5_py3.11_env). Rather than re-running
# install.ps1, this script pins the venv and the tool directories that are
# already present under D:\ProgramData\Espressif.
#
# Usage:
#   . .\tools\idf-env.ps1
#   idf -C firmware/esp32-s3-gateway set-target esp32s3
#
# `idf` is a thin wrapper around idf.py so callers do not need to know the
# Python path.

$ErrorActionPreference = 'Stop'

if (-not $env:IDF_TOOLS_PATH) {
    $env:IDF_TOOLS_PATH = 'D:\ProgramData\Espressif'
}

$idfRoot = Join-Path $env:IDF_TOOLS_PATH 'frameworks\esp-idf-v5.5.3'
if (-not (Test-Path $idfRoot)) {
    throw "ESP-IDF not found at $idfRoot. Set IDF_TOOLS_PATH or install ESP-IDF v5.5."
}

$pyEnv = Join-Path $env:IDF_TOOLS_PATH 'python_env\idf5.5_py3.11_env'
$python = Join-Path $pyEnv 'Scripts\python.exe'
if (-not (Test-Path $python)) {
    throw "ESP-IDF Python venv not found at $python."
}

# Tool versions this IDF install was set up with.
$toolDirs = @(
    'tools\riscv32-esp-elf\esp-14.2.0_20251107\riscv32-esp-elf\bin'
    'tools\xtensa-esp-elf\esp-14.2.0_20251107\xtensa-esp-elf\bin'
    'tools\esp32ulp-elf\2.38_20240113\esp32ulp-elf\bin'
    'tools\cmake\3.30.2\bin'
    'tools\ninja\1.12.1'
    'tools\idf-exe\1.0.3'
    'tools\ccache\4.11.2\ccache-4.11.2-windows-x86_64'
)

$env:IDF_PATH = $idfRoot
$env:IDF_PYTHON_ENV_PATH = $pyEnv
$env:IDF_PYTHON = $python

$prefix = ($toolDirs | ForEach-Object { Join-Path $env:IDF_TOOLS_PATH $_ }) -join ';'
$env:PATH = "$pyEnv\Scripts;$prefix;$env:PATH"

# These are set by activate.py on a healthy install; replicate what the build
# actually needs rather than running the broken export script.
$env:ESP_IDF_VERSION = '5.5.3'

function global:idf {
    & $env:IDF_PYTHON (Join-Path $env:IDF_PATH 'tools\idf.py') @args
}
