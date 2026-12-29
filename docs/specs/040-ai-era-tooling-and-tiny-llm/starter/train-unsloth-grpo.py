#!/usr/bin/env python3
"""Spec 040 reference training script: Unsloth/TRL CPT -> SFT -> GRPO with Bayan compiler reward.

Audited starter seed for remote GPU runs (Gate 2 canary / Gate 3 v1).
Verify current model IDs and Unsloth/TRL versions at execution time.
Never run heavy training or compiler verification loops on `mb1` without explicit owner approval.
"""

from __future__ import annotations

import argparse
import os
import re
import subprocess
import tempfile
from pathlib import Path
from typing import Any


GUARDRAIL_PATTERNS = (
    re.compile(r"\bunsafe\b"),
    re.compile(r"\btrustUnchecked\s*\("),
    re.compile(r"@allow\s*\("),
    re.compile(r'test\s+"[^"]*"\s*\{\s*\}'),
)


def extract_code(text: str) -> str:
    """Extract the last fenced code block, or the whole reply if none (Spec 025 R16)."""
    matches = re.findall(r"```(?:bayan|byn)?\n(.*?)```", text, re.DOTALL)
    if matches:
        return matches[-1].strip() + "\n"
    return text.strip() + "\n"


def score_bayan_completion(
    completion: str,
    tests_code: str,
    bayan_bin: str = "bayan",
    max_memory: str = "512M",
    timeout_sec: int = 15,
) -> float:
    """Compiler-in-the-loop GRPO reward matching Spec 040 Plan reward weights.

    Signals:
      +0.20 format clean (`bayan format --check`)
      +0.40 check clean (`bayan check --diagnostics json`, 0 errors)
      +0.10 lint clean (0 warnings/notes on solution.byn)
      +1.00 hidden tests pass (`bayan test`)
      -1.00 hard penalty if unrequested unsafe / trustUnchecked / @allow / empty test appears
    """
    code = extract_code(completion)
    for pat in GUARDRAIL_PATTERNS:
        if pat.search(code):
            return -1.0

    env = dict(os.environ)
    env["BAYAN_MAX_MEMORY"] = max_memory

    with tempfile.TemporaryDirectory(prefix="bayan-grpo-") as tmp_str:
        tmp = Path(tmp_str)
        (tmp / "src" / "app").mkdir(parents=True, exist_ok=True)
        (tmp / "tests").mkdir(parents=True, exist_ok=True)
        (tmp / "package.byn").write_text(
            'Package {\n    name: "local/grpo",\n    version: "0.1.0",\n    edition: 2027,\n    kind: .app,\n}\n',
            encoding="utf-8",
        )
        sol = tmp / "src" / "app" / "main.byn"
        sol.write_text(code, encoding="utf-8")
        if tests_code.strip():
            (tmp / "tests" / "hidden.test.byn").write_text(tests_code, encoding="utf-8")

        reward = 0.0
        try:
            fmt = subprocess.run(
                [bayan_bin, "format", "--check", str(sol)],
                cwd=tmp,
                env=env,
                capture_output=True,
                text=True,
                timeout=timeout_sec,
            )
            if fmt.returncode == 0:
                reward += 0.20

            chk = subprocess.run(
                [bayan_bin, "check", "--diagnostics", "json"],
                cwd=tmp,
                env=env,
                capture_output=True,
                text=True,
                timeout=timeout_sec,
            )
            if chk.returncode != 0:
                return reward
            reward += 0.40
            if not chk.stderr.strip():
                reward += 0.10

            if tests_code.strip():
                tst = subprocess.run(
                    [bayan_bin, "test"],
                    cwd=tmp,
                    env=env,
                    capture_output=True,
                    text=True,
                    timeout=timeout_sec,
                )
                if tst.returncode == 0:
                    reward += 1.00
        except subprocess.TimeoutExpired:
            return min(reward, 0.0)

        return reward


def build_model_and_tokenizer(args: argparse.Namespace) -> tuple[Any, Any]:
    """Load base checkpoint in bf16 with language-only LoRA adapters."""
    from unsloth import FastLanguageModel, FastVisionModel  # type: ignore[import-not-found]

    loader = FastVisionModel if args.vision_backbone else FastLanguageModel
    model, tokenizer = loader.from_pretrained(
        model_name=args.model,
        max_seq_length=args.max_seq_len,
        load_in_4bit=False,
        load_in_16bit=True,
        use_gradient_checkpointing="unsloth",
    )

    peft_kwargs: dict[str, Any] = {
        "r": args.lora_rank,
        "lora_alpha": args.lora_rank,
        "lora_dropout": 0,
        "bias": "none",
        "use_rslora": True,
        "random_state": args.seed,
    }
    if args.vision_backbone:
        peft_kwargs.update(
            {
                "finetune_vision_layers": False,
                "finetune_language_layers": True,
                "finetune_attention_modules": True,
                "finetune_mlp_modules": True,
            }
        )
    else:
        peft_kwargs["target_modules"] = [
            "q_proj",
            "k_proj",
            "v_proj",
            "o_proj",
            "gate_proj",
            "up_proj",
            "down_proj",
        ]

    model = loader.get_peft_model(model, **peft_kwargs)
    return model, tokenizer


def run_cpt_or_sft(args: argparse.Namespace, model: Any, tokenizer: Any) -> None:
    """Run Stage 1 (CPT) or Stage 2 (SFT) using TRL SFTTrainer."""
    from datasets import load_dataset  # type: ignore[import-not-found]
    from trl import SFTConfig, SFTTrainer  # type: ignore[import-not-found]

    dataset = load_dataset("json", data_files=args.data, split="train")

    if args.stage == "sft":
        def format_chat(batch: dict[str, Any]) -> dict[str, list[str]]:
            texts = [
                tokenizer.apply_chat_template(
                    msgs,
                    tokenize=False,
                    add_generation_prompt=False,
                    enable_thinking=False,
                )
                for msgs in batch["messages"]
            ]
            return {"text": texts}

        dataset = dataset.map(format_chat, batched=True)

    trainer = SFTTrainer(
        model=model,
        tokenizer=tokenizer,
        train_dataset=dataset,
        args=SFTConfig(
            dataset_text_field="text",
            max_length=args.max_seq_len,
            per_device_train_batch_size=args.batch_size,
            gradient_accumulation_steps=args.grad_accum,
            learning_rate=args.lr,
            lr_scheduler_type="cosine",
            warmup_ratio=0.05,
            num_train_epochs=args.epochs,
            bf16=True,
            packing=True,
            logging_steps=20,
            save_strategy="epoch",
            output_dir=args.output,
        ),
    )
    trainer.train()

    adapter_dir = f"{args.output}-adapter"
    model.save_pretrained(adapter_dir)
    if args.export_gguf:
        model.save_pretrained_gguf(
            f"{args.output}-gguf",
            tokenizer,
            quantization_method=args.gguf_quant,
        )


def run_grpo(args: argparse.Namespace, model: Any, tokenizer: Any) -> None:
    """Run Stage 3 (GRPO) optimizing directly against the Bayan compiler verifier."""
    from datasets import load_dataset  # type: ignore[import-not-found]
    from trl import GRPOConfig, GRPOTrainer  # type: ignore[import-not-found]

    dataset = load_dataset("json", data_files=args.data, split="train")

    def compiler_reward_fn(completions: list[str], tests: list[str], **_: Any) -> list[float]:
        return [
            score_bayan_completion(comp, test_src, bayan_bin=args.bayan)
            for comp, test_src in zip(completions, tests)
        ]

    trainer = GRPOTrainer(
        model=model,
        processing_class=tokenizer,
        reward_funcs=[compiler_reward_fn],
        train_dataset=dataset,
        args=GRPOConfig(
            max_prompt_length=args.max_seq_len // 2,
            max_completion_length=args.max_seq_len // 2,
            num_generations=4,
            per_device_train_batch_size=2,
            gradient_accumulation_steps=args.grad_accum,
            learning_rate=args.lr,
            num_train_epochs=args.epochs,
            bf16=True,
            logging_steps=10,
            output_dir=args.output,
        ),
    )
    trainer.train()
    model.save_pretrained(f"{args.output}-grpo-adapter")


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Bayan Unsloth/TRL CPT/SFT/GRPO starter script.")
    parser.add_argument("--stage", choices=["cpt", "sft", "grpo"], required=True)
    parser.add_argument("--model", default="unsloth/Qwen3.5-0.8B")
    parser.add_argument("--data", required=True, help="Path to strictly decontaminated JSONL dataset.")
    parser.add_argument("--output", default="out/bayan-coder-run")
    parser.add_argument("--bayan", default="bayan", help="Path to verified bayan compiler binary (for GRPO).")
    parser.add_argument("--vision-backbone", action="store_true", help="Use FastVisionModel and freeze vision layers.")
    parser.add_argument("--max-seq-len", type=int, default=4096)
    parser.add_argument("--lora-rank", type=int, default=64)
    parser.add_argument("--batch-size", type=int, default=4)
    parser.add_argument("--grad-accum", type=int, default=8)
    parser.add_argument("--epochs", type=int, default=3)
    parser.add_argument("--lr", type=float, default=1e-4)
    parser.add_argument("--seed", type=int, default=3407)
    parser.add_argument("--export-gguf", action="store_true")
    parser.add_argument("--gguf-quant", default="q4_k_m")
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    model, tokenizer = build_model_and_tokenizer(args)
    if args.stage in ("cpt", "sft"):
        run_cpt_or_sft(args, model, tokenizer)
    else:
        run_grpo(args, model, tokenizer)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
