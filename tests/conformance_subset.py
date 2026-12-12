"""Selected upstream conformance scenarios for the harmless loopback demo.
This is deliberately not the complete protocol conformance suite.
"""
import argparse
import json
import subprocess
from pathlib import Path

SCENARIOS = {
    "server-initialize": {"server-initialize"},
    "ping": {"ping"},
    "tools-list": {"tools-list"},
    "resources-list": {"resources-list"},
    "prompts-list": {"prompts-list"},
    "tools-call-simple-text": {"tools-call-simple-text"},
    "tools-call-image": {"tools-call-image"},
    "tools-call-audio": {"tools-call-audio"},
    "tools-call-embedded-resource": {"tools-call-embedded-resource"},
    "tools-call-mixed-content": {"tools-call-mixed-content"},
    "tools-call-error": {"tools-call-error"},
    "resources-read-text": {"resources-read-text"},
    "resources-read-binary": {"resources-read-binary"},
    "prompts-get-simple": {"prompts-get-simple"},
    "prompts-get-with-args": {"prompts-get-with-args"},
    "prompts-get-embedded-resource": {"prompts-get-embedded-resource"},
    "prompts-get-with-image": {"prompts-get-with-image"},
    "dns-rebinding-protection": {
        "localhost-host-rebinding-rejected", "localhost-host-valid-accepted"
    },
}

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("server", type=Path)
    parser.add_argument("--cli", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=False)
    server = subprocess.Popen([str(args.server.resolve()), "--conformance-fixtures"], stdout=subprocess.PIPE,
                              stderr=subprocess.PIPE, text=True)
    results = []
    try:
        line = server.stdout.readline().strip()
        if not line.startswith("READY http://127.0.0.1:"):
            raise RuntimeError("Demo failed to start on loopback")
        url = line.split(" ", 1)[1]
        for scenario, expected in SCENARIOS.items():
            result = subprocess.run(
                ["node", str(args.cli.resolve()), "server", "--url", url,
                 "--scenario", scenario, "--output-dir", str(args.output / scenario)],
                capture_output=True, text=True, encoding="utf-8", errors="replace",
                timeout=40,
            )
            (args.output / (scenario + ".log")).write_text(
                result.stdout + "\n" + result.stderr, encoding="utf-8")
            reports = list((args.output / scenario).rglob("checks.json"))
            checks = json.loads(reports[0].read_text("utf-8")) if len(reports) == 1 else []
            successful = {c["id"] for c in checks if c["status"] == "SUCCESS"}
            passed = (result.returncode == 0 and expected <= successful
                      and len(checks) >= len(expected)
                      and all(c["status"] == "SUCCESS" for c in checks))
            results.append({"scenario": scenario, "exit": result.returncode,
                            "checks": checks, "passed": passed})
            print(scenario, "PASS" if passed else "FAIL", flush=True)
    finally:
        server.terminate()
        server.communicate(timeout=10)
        (args.output / "summary.json").write_text(
            json.dumps(results, indent=2) + "\n", encoding="utf-8")
    if len(results) != len(SCENARIOS) or not all(r["passed"] for r in results):
        raise SystemExit(1)

if __name__ == "__main__":
    main()
