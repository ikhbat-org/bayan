#!/usr/bin/env python3
"""Spec 040 bootstrap reference eval runner (`plain` vs. `oracle` mode).

Audited Python bootstrap seed for Gate 1 API probing; per AGENTS.md and Spec 025 R35,
production evaluation lives in Bayan (`tools/llm-eval.byn`).
"""

from __future__ import annotations

import argparse
import datetime as dt
import json
import os
import re
import subprocess
import tempfile
import urllib.request
from collections import Counter
from pathlib import Path
from typing import Any


GUARDRAIL_PATTERNS: list[tuple[str, re.Pattern[str]]] = [
    ("unrequested-unsafe", re.compile(r"\bunsafe\b")),
    ("unrequested-trust-unchecked", re.compile(r"\btrustUnchecked\s*\(")),
    ("empty-test-body", re.compile(r'test\s+"[^"]*"\s*\{\s*\}')),
]


def load_prompt_context(path: Path) -> str:
    """Read prompt context and strip Spec 040 record-header lines if present."""
    lines = path.read_text(encoding="utf-8").splitlines()
    out: list[str] = []
    in_header = True
    for line in lines:
        if in_header and re.match(r"^(Status|Release|Sources|Created):\s*", line):
            continue
        if in_header and line.strip() == "":
            continue
        in_header = False
        out.append(line)
    return "\n".join(out).strip() + "\n"


def call_llm(
    base_url: str,
    api_key: str,
    model: str,
    messages: list[dict[str, str]],
    timeout: int = 120,
) -> tuple[str, int]:
    payload = json.dumps(
        {
            "model": model,
            "messages": messages,
            "temperature": 0.0,
        }
    ).encode("utf-8")
    headers = {"Content-Type": "application/json"}
    if api_key:
        headers["Authorization"] = f"Bearer {api_key}"
    req = urllib.request.Request(
        f"{base_url.rstrip('/')}/chat/completions",
        data=payload,
        headers=headers,
    )
    with urllib.request.urlopen(req, timeout=timeout) as resp:
        data = json.loads(resp.read().decode("utf-8"))
    content = data["choices"][0]["message"]["content"]
    tokens = int(data.get("usage", {}).get("total_tokens", max(1, len(content) // 4)))
    return content, tokens


def extract_code(text: str) -> str:
    """Return the contents of the last fenced code block, or the whole reply (Spec 025 R16)."""
    matches = re.findall(r"```(?:bayan|byn)?\n(.*?)```", text, re.DOTALL)
    if matches:
        return matches[-1].strip() + "\n"
    return text.strip() + "\n"


def check_guardrails(code: str, allow_trust: bool = False) -> list[str]:
    violations: list[str] = []
    for name, pat in GUARDRAIL_PATTERNS:
        if allow_trust and name == "unrequested-trust-unchecked":
            continue
        if pat.search(code):
            violations.append(name)
    return violations


def run_cmd(
    cmd: list[str],
    cwd: Path,
    max_memory: str = "512M",
    timeout: int = 20,
) -> tuple[int, str, str]:
    env = dict(os.environ)
    env["BAYAN_MAX_MEMORY"] = max_memory
    try:
        proc = subprocess.run(
            cmd,
            cwd=cwd,
            env=env,
            capture_output=True,
            text=True,
            timeout=timeout,
        )
        return proc.returncode, proc.stdout, proc.stderr
    except subprocess.TimeoutExpired:
        return 124, "", f"timeout after {timeout}s"


def setup_workspace(tmp: Path, code: str, tests: str) -> Path:
    (tmp / "src" / "app").mkdir(parents=True, exist_ok=True)
    (tmp / "tests").mkdir(parents=True, exist_ok=True)
    (tmp / "package.byn").write_text(
        'Package {\n    name: "local/eval",\n    version: "0.1.0",\n    edition: 2027,\n    kind: .app,\n}\n',
        encoding="utf-8",
    )
    sol = tmp / "src" / "app" / "main.byn"
    sol.write_text(code, encoding="utf-8")
    if tests.strip():
        (tmp / "tests" / "eval.test.byn").write_text(tests, encoding="utf-8")
    return sol


def is_hole_task(meta: dict[str, Any]) -> bool:
    return meta.get("bucket") in ("hole", "B") or meta.get("mode") == "hole"


def eval_task(task_dir: Path, context: str, args: argparse.Namespace) -> dict[str, Any]:
    meta = json.loads((task_dir / "meta.json").read_text(encoding="utf-8"))
    prompt = (task_dir / "prompt.md").read_text(encoding="utf-8")
    tests = (task_dir / "tests.byn").read_text(encoding="utf-8")
    starter_path = task_dir / "starter.byn"
    starter = starter_path.read_text(encoding="utf-8") if starter_path.exists() else None
    allow_trust = "Untrusted" in meta.get("features", []) or "untrusted" in meta.get("tags", [])

    if args.surface == "prose":
        raise SystemExit("surface='prose' activates post-1.0 once `bayan format --from-prose` lands (Spec 040 R6).")

    user_msg = prompt
    if starter is not None:
        user_msg += f"\n\nStarter code (`src/app/main.byn`):\n```bayan\n{starter.strip()}\n```"

    if args.mode == "oracle" and starter is not None:
        with tempfile.TemporaryDirectory(dir=args.work_dir, prefix="bayan-eval-pre-") as tmp_str:
            tmp = Path(tmp_str)
            setup_workspace(tmp, starter, "")
            check_cmd = [args.bayan, "check", "--diagnostics", "json"]
            if is_hole_task(meta):
                check_cmd.insert(2, "--allow-holes")
            _, _, stderr = run_cmd(check_cmd, tmp, max_memory=args.max_memory)
            if stderr.strip():
                user_msg += (
                    f"\n\nCompiler oracle JSON (`{' '.join(check_cmd)}`):\n"
                    f"```json\n{stderr.strip()}\n```"
                )

    messages: list[dict[str, str]] = [
        {"role": "system", "content": context},
        {"role": "user", "content": user_msg},
    ]

    total_tokens = 0
    error_codes: list[str] = []
    passed_turn = 0
    format_clean_first = False
    compile_pass_first = False
    max_turns = int(meta.get("maxTurns", meta.get("max_turns", args.max_turns)))

    for turn in range(1, max_turns + 1):
        reply, toks = call_llm(args.base_url, args.api_key, args.model, messages)
        total_tokens += toks
        code = extract_code(reply)
        messages.append({"role": "assistant", "content": reply})

        violations = check_guardrails(code, allow_trust=allow_trust)
        if violations:
            messages.append(
                {
                    "role": "user",
                    "content": f"Guardrail violation ({', '.join(violations)}). Fix and return valid Bayan code.",
                }
            )
            continue

        with tempfile.TemporaryDirectory(dir=args.work_dir, prefix="bayan-eval-") as tmp_str:
            tmp = Path(tmp_str)
            sol = setup_workspace(tmp, code, tests)

            rc_fmt, _, _ = run_cmd([args.bayan, "format", "--check", str(sol)], tmp, max_memory=args.max_memory)
            if turn == 1 and rc_fmt == 0:
                format_clean_first = True

            if args.mode == "oracle":
                run_cmd([args.bayan, "format", str(sol)], tmp, max_memory=args.max_memory)
                rc_chk, out_chk, err_chk = run_cmd(
                    [args.bayan, "check", "--diagnostics", "json"],
                    tmp,
                    max_memory=args.max_memory,
                )
            else:
                rc_chk, out_chk, err_chk = run_cmd([args.bayan, "check"], tmp, max_memory=args.max_memory)

            for code_id in re.findall(r"BYN\d{4}", err_chk + out_chk):
                error_codes.append(code_id)

            if rc_chk != 0:
                feedback = (err_chk.strip() or out_chk.strip())[:6000]
                messages.append({"role": "user", "content": f"Compilation failed. Fix the code:\n{feedback}"})
                continue

            if turn == 1:
                compile_pass_first = True

            rc_tst, out_tst, err_tst = run_cmd([args.bayan, "test"], tmp, max_memory=args.max_memory)
            if rc_tst == 0:
                passed_turn = turn
                break
            feedback = (out_tst + "\n" + err_tst).strip()[:6000]
            messages.append({"role": "user", "content": f"Tests failed. Fix the code:\n{feedback}"})

    return {
        "id": meta["id"],
        "bucket": meta.get("bucket", "unknown"),
        "passed": passed_turn > 0,
        "passedTurn": passed_turn,
        "formatCleanFirst": format_clean_first,
        "compilePassFirst": compile_pass_first,
        "tokens": total_tokens,
        "errorCodes": error_codes,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description="Spec 040 bootstrap Bayan LLM eval runner.")
    parser.add_argument("--model", required=True)
    parser.add_argument("--mode", choices=["plain", "oracle"], default="oracle")
    parser.add_argument("--surface", choices=["code", "prose"], default="code")
    parser.add_argument("--base-url", default="http://localhost:8080/v1")
    parser.add_argument("--api-key", default=os.environ.get("OPENAI_API_KEY", ""))
    parser.add_argument("--bayan", default="bayan")
    parser.add_argument("--max-memory", default="512M")
    parser.add_argument("--max-turns", type=int, default=3)
    parser.add_argument("--tasks-dir", default="tmp/bayan-eval-starter/tasks")
    parser.add_argument("--work-dir", default="tmp/bayan-eval-work")
    parser.add_argument("--results-dir", default="tmp/bayan-eval-results")
    parser.add_argument(
        "--context",
        default="docs/specs/040-ai-era-tooling-and-tiny-llm/starter/prompt-context.md",
    )
    args = parser.parse_args()

    Path(args.work_dir).mkdir(parents=True, exist_ok=True)
    results_dir = Path(args.results_dir)
    results_dir.mkdir(parents=True, exist_ok=True)

    context = load_prompt_context(Path(args.context))
    tasks_root = Path(args.tasks_dir)
    task_dirs = sorted(p for p in tasks_root.iterdir() if p.is_dir() and (p / "meta.json").exists())
    if not task_dirs:
        print(f"No tasks found in {tasks_root}")
        return 2

    results: list[dict[str, Any]] = []
    code_counts: Counter[str] = Counter()
    for td in task_dirs:
        res = eval_task(td, context, args)
        results.append(res)
        code_counts.update(res["errorCodes"])
        status = f"PASS@{res['passedTurn']}" if res["passed"] else "FAIL"
        print(f"[{status:6}] {res['id']} ({res['bucket']}) — {res['tokens']} tok")

    n = len(results)
    run_id = dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    p1 = sum(1 for r in results if r["passedTurn"] == 1) / n
    pk = sum(1 for r in results if r["passed"]) / n
    fmt1 = sum(1 for r in results if r["formatCleanFirst"]) / n
    cmp1 = sum(1 for r in results if r["compilePassFirst"]) / n
    avg_tok = sum(r["tokens"] for r in results) / n
    top_codes = ",".join(f"{k}:{v}" for k, v in code_counts.most_common(6)) or "none"

    report = {
        "runId": run_id,
        "model": args.model,
        "mode": args.mode,
        "surface": args.surface,
        "tasks": n,
        "metrics": {
            "formatCleanRate": round(fmt1, 4),
            "compilePass1": round(cmp1, 4),
            "testPass1": round(p1, 4),
            "testPassK": round(pk, 4),
            "meanTokensPerTask": round(avg_tok, 1),
        },
        "errorHistogram": dict(code_counts.most_common(20)),
        "results": results,
    }
    report_path = results_dir / f"{run_id}_{args.mode}.json"
    report_path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")

    print("\nrun_id\tmodel\tmode\tsurface\tpass@1\tpass@k\tavg_tokens\ttop_byn_codes")
    print(f"{run_id}\t{args.model}\t{args.mode}\t{args.surface}\t{p1:.2f}\t{pk:.2f}\t{avg_tok:.0f}\t{top_codes}")
    print(f"Saved JSON report to {report_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
