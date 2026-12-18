#!/bin/bash
set -eu
cd "$(dirname "$0")"
echo "First launch downloads the separator and model. Audio stays on your Mac."
if [[ "${1:-}" == "--separate" ]]; then set -- test_reference.py --separate; elif [[ "${1:-}" == "--batch" ]]; then set -- References.py --batch "$2"; else set -- References.py; fi
exec ./uv run --no-project --python 3.11 --with 'numpy==1.26.4' --with 'torch==2.2.2' --with 'torchaudio==2.2.2' --with 'soundfile==0.13.1' --with 'demucs==4.0.1' "$@"
