#!/bin/bash
# Safe one-command policy pointer rollback & SHA-256 verification helper (S6-05).
# Never edits SimCore/ or launches UnrealEditor.
set -euo pipefail

state_file=""
mode=""
bundle_dir=""
expected_schema_hash=""

usage() {
  echo "usage: $0 --state-file PATH --mode off|shadow|enabled [--bundle-dir DIR] [--expected-schema-hash HEX]" >&2
  exit 2
}

while [ $# -gt 0 ]; do
  case "$1" in
    --state-file) [ $# -ge 2 ] || usage; state_file="$2"; shift 2 ;;
    --mode) [ $# -ge 2 ] || usage; mode="$2"; shift 2 ;;
    --bundle-dir) [ $# -ge 2 ] || usage; bundle_dir="$2"; shift 2 ;;
    --expected-schema-hash) [ $# -ge 2 ] || usage; expected_schema_hash="$2"; shift 2 ;;
    *) usage ;;
  esac
done

[ -n "$state_file" ] || usage
case "$mode" in
  off|shadow|enabled) ;;
  *) usage ;;
esac

state_dir=$(dirname "$state_file")
mkdir -p "$state_dir"

weights_sha=""
schema_hash=""
resolved_bundle=""

if [ "$mode" != "off" ]; then
  [ -n "$bundle_dir" ] || { echo "error: --bundle-dir is required for mode=$mode" >&2; exit 2; }
  for f in schema.json weights.bin weights.sha256; do
    if [ ! -f "$bundle_dir/$f" ]; then
      echo "error: missing bundle file: $bundle_dir/$f" >&2
      exit 1
    fi
  done
  resolved_bundle=$(cd "$bundle_dir" && pwd)

  if command -v shasum >/dev/null 2>&1; then
    actual_sha=$(shasum -a 256 "$resolved_bundle/weights.bin" | awk '{print tolower($1)}')
  else
    actual_sha=$(sha256sum "$resolved_bundle/weights.bin" | awk '{print tolower($1)}')
  fi

  verify_json=$(python3 - "$resolved_bundle/schema.json" "$resolved_bundle/weights.sha256" "$actual_sha" "$expected_schema_hash" <<'PY'
import json, sys
from pathlib import Path

schema_path, sha_path, actual_sha, exp_hash = sys.argv[1:5]
schema = json.loads(Path(schema_path).read_text(encoding="utf-8"))
file_tok = Path(sha_path).read_text(encoding="utf-8").strip().split()[0].lower()
schema_sha = str(schema.get("weights_sha256", "")).strip().lower()
obs_hash = str(schema.get("observation_schema_hash", "")).strip()

if len(file_tok) != 64 or file_tok != actual_sha:
    print(f"error: weights.sha256 mismatch (file={file_tok}, actual={actual_sha})", file=sys.stderr)
    sys.exit(1)
if len(schema_sha) != 64 or schema_sha != actual_sha:
    print(f"error: schema.json weights_sha256 mismatch (schema={schema_sha}, actual={actual_sha})", file=sys.stderr)
    sys.exit(1)
if exp_hash:
    norm_exp = int(exp_hash, 16) if exp_hash.lower().startswith("0x") else int(exp_hash)
    norm_obs = int(obs_hash, 16) if obs_hash.lower().startswith("0x") else int(obs_hash)
    if norm_exp != norm_obs:
        print(f"error: observation_schema_hash mismatch (expected={hex(norm_exp)}, actual={hex(norm_obs)})", file=sys.stderr)
        sys.exit(1)
print(json.dumps({"weights_sha256": actual_sha, "observation_schema_hash": obs_hash}))
PY
  )
  weights_sha=$(python3 -c 'import json,sys; print(json.loads(sys.argv[1])["weights_sha256"])' "$verify_json")
  schema_hash=$(python3 -c 'import json,sys; print(json.loads(sys.argv[1])["observation_schema_hash"])' "$verify_json")
fi

# Atomic write with backup of previous manifest.
if [ -f "$state_file" ]; then
  cp "$state_file" "${state_file}.bak"
fi
tmp_file="${state_file}.tmp.$$"
python3 - "$tmp_file" "$mode" "$resolved_bundle" "$weights_sha" "$schema_hash" <<'PY'
import datetime, json, sys
from pathlib import Path
tmp, mode, bdir, wsha, shash = sys.argv[1:6]
doc = {
    "mode": mode,
    "policy_dir": bdir if mode != "off" else None,
    "weights_sha256": wsha if mode != "off" else None,
    "observation_schema_hash": shash if mode != "off" else None,
    "updated_at_utc": datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
}
Path(tmp).write_text(json.dumps(doc, indent=2) + "\n", encoding="utf-8")
PY
mv "$tmp_file" "$state_file"

echo "policy state updated: $state_file (mode=$mode)"
if [ "$mode" = "off" ]; then
  echo "smoke verify: bash YFootball2027Unreal/Tools/Match46/check.sh && YF_REPORT=/tmp/yf_rollback_smoke bash YFootball2027Unreal/Tools/MatchAI/verify.sh quick"
else
  echo "smoke verify: <bench_policy> --policy-dir \"$resolved_bundle\" --matches 4 --minutes 2"
fi
