#!/bin/bash
set -eu
cd "$(dirname "$0")"
echo "First launch downloads the separator and model. Audio stays on your Mac."
exec ./uv run --no-project --python 3.11 --with 'numpy==1.26.4' --with 'torch==2.2.2' --with 'torchaudio==2.2.2' --with 'soundfile==0.13.1' --with 'demucs==4.0.1' References.py
