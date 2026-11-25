"""Check manifest names against a fresh local Codex app-server skill inventory."""
import json
import os
from pathlib import Path
import subprocess
import sys


def request(process, request_id, method, params):
    message = {"id": request_id, "method": method, "params": params}
    process.stdin.write(json.dumps(message) + "\n")
    process.stdin.flush()
    for line in process.stdout:
        response = json.loads(line)
        if response.get("id") == request_id:
            if "error" in response:
                raise RuntimeError(response["error"])
            return response["result"]
    raise RuntimeError("App server closed before replying")


def main():
    manifest = json.loads(Path(__file__).with_name("manifest.json").read_text())
    expected = {Path(path).name for source in manifest for path in source["paths"]}
    with subprocess.Popen(
        [sys.argv[1], "app-server", "--listen", "stdio://"],
        stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, encoding="utf-8",
    ) as process:
        try:
            request(process, 1, "initialize", {"clientInfo": {"name": "inventory", "version": "1"}})
            result = request(process, 2, "skills/list", {"cwds": [os.getcwd()], "forceReload": True})
            skills = result["data"][0]["skills"]
            enabled = {s["name"] for s in skills if s.get("enabled", True)}
            print(f"{len(expected & enabled)}/{len(expected)} enabled; missing: {sorted(expected - enabled)}")
            return int(bool(expected - enabled))
        finally:
            process.kill()


if __name__ == "__main__":
    sys.exit(main())
