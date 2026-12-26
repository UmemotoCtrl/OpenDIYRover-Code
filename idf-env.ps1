# Dot-source this file from PowerShell: . .\idf-env.ps1
$env:IDF_TOOLS_PATH = Join-Path $PSScriptRoot '.espressif'
$env:IDF_TARGET = 'esp32s3'
$env:IDF_PYTHON_ENV_PATH = Join-Path $PSScriptRoot '.idf-venv'
$env:PATH = (Join-Path $env:IDF_PYTHON_ENV_PATH 'Scripts') + ';' + $env:PATH
. (Join-Path $PSScriptRoot 'esp-idf\export.ps1')
