$env:IDF_TOOLS_PATH = 'C:\rover-idf-tools'
$env:IDF_TARGET = 'esp32s3'
$env:IDF_PYTHON_ENV_PATH = Join-Path $PSScriptRoot '.idf-venv'
$env:PATH = (Join-Path $env:IDF_PYTHON_ENV_PATH 'Scripts') + ';' + $env:PATH
. (Join-Path $PSScriptRoot 'esp-idf\export.ps1')
