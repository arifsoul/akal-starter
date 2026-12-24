$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot

if (-not (Test-Path ".venv")) {
    Write-Host "[1/3] Membuat virtual environment (.venv)..."
    python -m venv .venv
}

& .\.venv\Scripts\Activate.ps1

Write-Host "[2/3] Memeriksa & memasang dependensi..."
pip install -q -r requirements.txt

if ($args.Count -gt 0 -and $args[0] -eq "--cli") {
    $rest = $args | Select-Object -Skip 1
    Write-Host "[3/3] Menjalankan Akal RAG CLI..."
    python rag_cli.py @rest
} else {
    Write-Host "[3/3] Menjalankan Web UI RAG di http://localhost:8000 ..."
    python app.py
}
