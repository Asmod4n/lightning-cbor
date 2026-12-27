# Fetches Shiki from npm: only the versions of package-lock.json, and no program of a package runs.
set -e
cd "$(dirname "$0")"
python3 -I check_packages.py package-lock.json
npm ci --ignore-scripts --no-fund --no-audit
npm audit signatures
