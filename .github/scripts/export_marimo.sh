#!/usr/bin/env bash
# Export the marimo apps of the documentation into the built site: the explorer as a
# read-only app and the notebooks as editable notebooks. The notebooks first run as
# scripts, which reports errors faster than the browser test.
# Usage: export_marimo.sh <site directory>
set -euo pipefail
site=$1
marimo export html-wasm docs/marimo/explorer.py --output "$site/explorer" \
  --mode run --no-show-code
# marimo adds instructions for coding agents to the export
rm -f "$site/explorer/CLAUDE.md"
shopt -s nullglob
for notebook in docs/marimo/notebooks/*.py; do
  python "$notebook" > /dev/null
  output="$site/notebooks/$(basename "$notebook" .py)"
  marimo export html-wasm "$notebook" --output "$output" --mode edit
  rm -f "$output/CLAUDE.md"
  # The export disables running cells on load in the configuration that it embeds
  perl -pi -e 's/"auto_instantiate": false/"auto_instantiate": true/' "$output/index.html"
  grep --quiet '"auto_instantiate": true' "$output/index.html"
done
