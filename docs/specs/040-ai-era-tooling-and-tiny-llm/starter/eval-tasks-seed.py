#!/usr/bin/env python3
"""Spec 040 starter seed generator: 25 bayan-eval v0 tasks (A01-D02).

Audited against Bayan 0.5.9 diagnostic codes (Spec 038):
  - BYN2365 TypedHole (was BYN2249)
  - BYN3323 ModifiedWhileBorrowed (was BYN3004)
  - BYN2300 TypeMismatch (was BYN2202)
  - BYN3203 UseAfterMove (was BYN2781)
  - BYN5104 ArgumentNeedsParticle / BYN2501 UnknownParameter (was BYN5005)
  - BYN2801 RenamedMember + BYN1801 SemicolonInput + BYN1811 ParenthesizedCondition (was BYN2230/BYN1040)
  - BYN6003 EffectNotDeclared (was BYN6002)

NOTE: These tasks are starter seeds for Spec 040 Gate 1. Before promoting any task into
`evals/llm/tasks/`, write its verified `reference/solution.byn` and run `tools/llm-eval.byn recheck`
on `wp1` (Spec 025 R8/R23).
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path
from typing import Any


TASKS: list[dict[str, Any]] = [
    # --- BUCKET A: GREENFIELD (A01-A10) ---
    {
        "dir": "A01-parse-amount",
        "meta": {
            "id": "A01",
            "bucket": "greenfield",
            "surfaces": ["code", "prose"],
            "maxTurns": 3,
            "features": ["dec", "fails", "union error"],
        },
        "prompt": (
            "Write a `public union error MoneyError` with cases `empty` and `badAmount`, and a "
            "`public dec parseAmount(string text) fails MoneyError` function.\n"
            "- Fail with `.empty` if `text.isEmpty`.\n"
            "- Parse with `dec.tryParse(text)`, failing with `.badAmount` if null or `< 0.0dec`.\n"
            "- Return the parsed `dec`.\n"
        ),
        "tests": (
            'test "parseAmount handles valid, empty, and negative inputs" {\n'
            '    assert try parseAmount("12.50") == 12.50dec\n'
            '    assert try parseAmount("0") == 0dec\n'
            '    assert parseAmount("") fails MoneyError.empty\n'
            '    assert parseAmount("-1.00") fails MoneyError.badAmount\n'
            '    assert parseAmount("abc") fails MoneyError.badAmount\n'
            "}\n"
        ),
    },
    {
        "dir": "A02-zakat-due",
        "meta": {
            "id": "A02",
            "bucket": "greenfield",
            "surfaces": ["code", "prose"],
            "maxTurns": 3,
            "features": ["dec", "expects"],
        },
        "prompt": (
            "Write `public dec computeZakat(dec wealth, at dec nisab) expects wealth >= 0dec && nisab > 0dec`.\n"
            "- Return `0dec` if `wealth < nisab`.\n"
            "- Otherwise return `(wealth * 0.025dec).rounded(digits: 2)`.\n"
        ),
        "tests": (
            'test "computeZakat checks nisab threshold and rounds to 2 digits" {\n'
            "    assert computeZakat(500dec, at: 1000dec) == 0dec\n"
            "    assert computeZakat(1000dec, at: 1000dec) == 25.00dec\n"
            "    assert computeZakat(2500.50dec, at: 1000dec) == 62.51dec\n"
            "}\n"
        ),
    },
    {
        "dir": "A03-shipping-units",
        "meta": {
            "id": "A03",
            "bucket": "greenfield",
            "surfaces": ["code", "prose"],
            "maxTurns": 3,
            "features": ["unit", "ceiling"],
        },
        "prompt": (
            "Declare `public unit Grams(g): i64` and `public unit Kilograms(kg) = 1000 g`.\n"
            "Write `public i64 shippingFee(Grams weight, at i64 ratePerKg)` returning `0` when `weight <= 0g`, "
            "otherwise `i64(weight.ceiling<Kilograms>()) * ratePerKg`.\n"
        ),
        "tests": (
            'test "shippingFee rounds up to whole kilograms" {\n'
            "    assert shippingFee(0g, at: 5) == 0\n"
            "    assert shippingFee(1000g, at: 5) == 5\n"
            "    assert shippingFee(1001g, at: 5) == 10\n"
            "}\n"
        ),
    },
    {
        "dir": "A04-requires-validation",
        "meta": {
            "id": "A04",
            "bucket": "greenfield",
            "surfaces": ["code", "prose"],
            "maxTurns": 3,
            "features": ["type distinct", "requires", "fails"],
        },
        "prompt": (
            "Declare `public type distinct Rating = i64 requires it in 1..=5`.\n"
            "Write `public bool isValidRating(i64 raw)` that attempts `Rating(raw)` and returns `true` on success "
            "or `false` on validation failure.\n"
        ),
        "tests": (
            'test "isValidRating accepts 1..=5 only" {\n'
            "    assert !isValidRating(0)\n"
            "    assert isValidRating(1)\n"
            "    assert isValidRating(5)\n"
            "    assert !isValidRating(6)\n"
            "}\n"
        ),
    },
    {
        "dir": "A05-order-typestate",
        "meta": {
            "id": "A05",
            "bucket": "greenfield",
            "surfaces": ["code"],
            "maxTurns": 3,
            "features": ["states", "becomes", "ref this"],
        },
        "prompt": (
            "Define `public struct Parcel` with `public i64 id` and `states { draft; sealed(i64 sealCode) }`.\n"
            "Add `public void seal(ref this is .draft, with i64 code) becomes .sealed` that transitions to "
            "`.sealed(sealCode: code)`.\n"
        ),
        "tests": (
            'test "Parcel.seal transitions from draft to sealed" {\n'
            "    var parcel = Parcel.draft { id: 10 }\n"
            "    parcel.seal(with: 777)\n"
            "    assert parcel is .sealed\n"
            "    assert parcel.sealCode == 777\n"
            "}\n"
        ),
    },
    {
        "dir": "A06-list-where-select-sort",
        "meta": {
            "id": "A06",
            "bucket": "greenfield",
            "surfaces": ["code"],
            "maxTurns": 3,
            "features": ["List.where", "List.select", "List.sort", "uses alloc"],
        },
        "prompt": (
            "Write `public List<i64> positiveDoubledSorted(List<i64> xs) uses alloc` that filters elements `> 0`, "
            "doubles them with `select`, sorts the result ascending with `sort(by:)`, and returns it.\n"
        ),
        "tests": (
            'test "positiveDoubledSorted filters, doubles, and sorts" {\n'
            "    let List<i64> input = [3, -2, 0, 1, 2]\n"
            "    let out = positiveDoubledSorted(input)\n"
            "    assert out.length == 3\n"
            "    assert out[0] == 2\n"
            "    assert out[1] == 4\n"
            "    assert out[2] == 6\n"
            "}\n"
        ),
    },
    {
        "dir": "A07-strbuf-csv-format",
        "meta": {
            "id": "A07",
            "bucket": "greenfield",
            "surfaces": ["code"],
            "maxTurns": 3,
            "features": ["StrBuf", "uses alloc"],
        },
        "prompt": (
            "Write `public string joinCsv(List<string> items) uses alloc` using `StrBuf` to join `items` "
            "with `,` and return the finished string.\n"
        ),
        "tests": (
            'test "joinCsv joins empty, single, and multiple items" {\n'
            "    let List<string> empty = []\n"
            '    assert joinCsv(empty) == ""\n'
            '    let List<string> one = ["alpha"]\n'
            '    assert joinCsv(one) == "alpha"\n'
            '    let List<string> many = ["a", "b", "c"]\n'
            '    assert joinCsv(many) == "a,b,c"\n'
            "}\n"
        ),
    },
    {
        "dir": "A08-catch-switch-defer",
        "meta": {
            "id": "A08",
            "bucket": "greenfield",
            "surfaces": ["code"],
            "maxTurns": 3,
            "features": ["catch switch", "defer failing", "fails"],
        },
        "prompt": (
            "Define `public union error StepError { empty; tooLarge }`.\n"
            "Write `public i64 parsePositiveUnder100(string raw) fails StepError` (fail `.empty` if empty, "
            "fail `.tooLarge` if unparseable or `<= 0` or `>= 100`).\n"
            "Write `public i64 safeRead(string raw)` using `catch switch` to return `-1` for `.empty` and `-2` for `.tooLarge`.\n"
        ),
        "tests": (
            'test "safeRead maps StepError variants via catch switch" {\n'
            '    assert safeRead("42") == 42\n'
            '    assert safeRead("") == -1\n'
            '    assert safeRead("100") == -2\n'
            '    assert safeRead("0") == -2\n'
            "}\n"
        ),
    },
    {
        "dir": "A09-untrusted-gate",
        "meta": {
            "id": "A09",
            "bucket": "greenfield",
            "surfaces": ["code"],
            "maxTurns": 3,
            "features": ["Untrusted", "fails"],
        },
        "prompt": (
            "Define `public union error TagError { invalid }`.\n"
            "Write `public string cleanTag(Untrusted<string> raw) fails TagError` that checks `raw.isEmpty` or "
            "`raw.length > 16` (failing `.invalid`), and otherwise clears taint via `trustUnchecked() because \"...\"` "
            "and returns the clean `string`.\n"
        ),
        "tests": (
            'test "cleanTag rejects empty and overlong untrusted input" {\n'
            '    assert try cleanTag(Untrusted("order-1")) == "order-1"\n'
            '    assert cleanTag(Untrusted("")) fails TagError.invalid\n'
            '    assert cleanTag(Untrusted("0123456789abcdefX")) fails TagError.invalid\n'
            "}\n"
        ),
    },
    {
        "dir": "A10-word-freq",
        "meta": {
            "id": "A10",
            "bucket": "greenfield",
            "surfaces": ["code"],
            "maxTurns": 3,
            "features": ["Map", "List", "uses alloc"],
        },
        "prompt": (
            "Write `public i64 countOccurrences(List<string> words, for string target)` returning how many elements "
            "in `words` equal `target`.\n"
        ),
        "tests": (
            'test "countOccurrences counts matching strings" {\n'
            '    let List<string> words = ["salam", "bayan", "salam", "kit"]\n'
            '    assert countOccurrences(words, for: "salam") == 2\n'
            '    assert countOccurrences(words, for: "none") == 0\n'
            "}\n"
        ),
    },
    # --- BUCKET B: TYPED HOLES (`???`, BYN2365) ---
    {
        "dir": "B01-typestate-hole",
        "meta": {
            "id": "B01",
            "bucket": "hole",
            "surfaces": ["code"],
            "maxTurns": 3,
            "features": ["BYN2365", "states", "become"],
        },
        "prompt": (
            "Fill the two `???` typed holes in `Order.ship` so the order preserves its `paymentId` from `.paid` "
            "and stores `code` as `tracking`."
        ),
        "starter": (
            "public struct Order {\n"
            "    public i64 id\n"
            "\n"
            "    states {\n"
            "        placed\n"
            "        paid(i64 paymentId)\n"
            "        shipped(i64 paymentId, string tracking)\n"
            "    }\n"
            "\n"
            "    public void ship(ref this is .paid, string code) becomes .shipped {\n"
            "        become .shipped(paymentId: ???, tracking: ???)\n"
            "    }\n"
            "}\n"
        ),
        "tests": (
            'test "ship preserves paymentId and records tracking" {\n'
            "    var order = Order.paid { id: 7, paymentId: 901 }\n"
            '    order.ship("TRK-42")\n'
            "    assert order is .shipped\n"
            "    assert order.paymentId == 901\n"
            '    assert order.tracking == "TRK-42"\n'
            "}\n"
        ),
    },
    {
        "dir": "B02-particle-unit-hole",
        "meta": {
            "id": "B02",
            "bucket": "hole",
            "surfaces": ["code"],
            "maxTurns": 3,
            "features": ["BYN2365", "unit", "particles"],
        },
        "prompt": (
            "Fill the two `???` holes in `payFee` to call `transfer` moving `fee` from `buyer` to `treasury`."
        ),
        "starter": (
            "public unit Cents(c): i64\n"
            "\n"
            "public struct Account {\n"
            "    public Cents balance\n"
            "}\n"
            "\n"
            "public union error LedgerError {\n"
            "    insufficientFunds\n"
            "}\n"
            "\n"
            "public (Account payer, Account payee) transfer(Cents amount, from Account payer, to Account payee) fails LedgerError {\n"
            "    fail .insufficientFunds if payer.balance < amount\n"
            "    return (Account { balance: payer.balance - amount }, Account { balance: payee.balance + amount })\n"
            "}\n"
            "\n"
            "public (Account payer, Account payee) payFee(Account buyer, to Account treasury, Cents fee) fails LedgerError {\n"
            "    return try transfer(???, from: buyer, to: ???)\n"
            "}\n"
        ),
        "tests": (
            'test "payFee moves cents between accounts" {\n'
            "    let a = Account { balance: 500c }\n"
            "    let b = Account { balance: 100c }\n"
            "    let (a2, b2) = try payFee(a, to: b, fee: 150c)\n"
            "    assert a2.balance == 350c\n"
            "    assert b2.balance == 250c\n"
            "}\n"
        ),
    },
    {
        "dir": "B03-narrowed-state-hole",
        "meta": {
            "id": "B03",
            "bucket": "hole",
            "surfaces": ["code"],
            "maxTurns": 3,
            "features": ["BYN2365", "typestate narrowing"],
        },
        "prompt": (
            "Fill the `???` hole so `receiptNumber` returns `ticket.receiptId` when the ticket is `.paid` and `0` otherwise."
        ),
        "starter": (
            "public struct Ticket {\n"
            "    public i64 id\n"
            "\n"
            "    states {\n"
            "        open\n"
            "        paid(i64 receiptId)\n"
            "    }\n"
            "}\n"
            "\n"
            "public i64 receiptNumber(Ticket ticket) {\n"
            "    if ticket is .paid {\n"
            "        return ???\n"
            "    }\n"
            "    return 0\n"
            "}\n"
        ),
        "tests": (
            'test "receiptNumber reads narrowed state payload" {\n'
            "    let a = Ticket.open { id: 1 }\n"
            "    let b = Ticket.paid { id: 2, receiptId: 404 }\n"
            "    assert receiptNumber(a) == 0\n"
            "    assert receiptNumber(b) == 404\n"
            "}\n"
        ),
    },
    {
        "dir": "B04-if-let-hole",
        "meta": {
            "id": "B04",
            "bucket": "hole",
            "surfaces": ["code"],
            "maxTurns": 3,
            "features": ["BYN2365", "if let"],
        },
        "prompt": (
            "Fill the `???` hole inside the `if let` block to return the found guest's `seats` count doubled."
        ),
        "starter": (
            "public struct Guest {\n"
            "    public string name\n"
            "    public i64 seats\n"
            "}\n"
            "\n"
            "public i64 reservedPlates(Guest? found) {\n"
            "    if let guest = found {\n"
            "        return ???\n"
            "    }\n"
            "    return 0\n"
            "}\n"
        ),
        "tests": (
            'test "reservedPlates doubles seats when present" {\n'
            "    assert reservedPlates(null) == 0\n"
            '    assert reservedPlates(Guest { name: "Zayd", seats: 3 }) == 6\n'
            "}\n"
        ),
    },
    {
        "dir": "B05-pure-effect-hole",
        "meta": {
            "id": "B05",
            "bucket": "hole",
            "surfaces": ["code"],
            "maxTurns": 3,
            "features": ["BYN2365", "pure effects"],
        },
        "prompt": (
            "Fill the `???` hole in `clampScore` so it returns `x` clamped to `[0, 100]` without adding any `uses` effects."
        ),
        "starter": (
            "public i64 clampScore(i64 x) {\n"
            "    return 0 if x < 0\n"
            "    return 100 if x > 100\n"
            "    return ???\n"
            "}\n"
        ),
        "tests": (
            'test "clampScore stays within 0..=100" {\n'
            "    assert clampScore(-5) == 0\n"
            "    assert clampScore(42) == 42\n"
            "    assert clampScore(150) == 100\n"
            "}\n"
        ),
    },
    {
        "dir": "B06-post-move-hole",
        "meta": {
            "id": "B06",
            "bucket": "hole",
            "surfaces": ["code"],
            "maxTurns": 3,
            "features": ["BYN2365", "unique", "move"],
        },
        "prompt": (
            "Fill the `???` hole in `movedLength` to return the length of the moved list `dst` (not the moved-from `src`)."
        ),
        "starter": (
            "public i64 movedLength() uses alloc {\n"
            "    let List<i64> src = [10, 20, 30]\n"
            "    let dst = move src\n"
            "    return ???\n"
            "}\n"
        ),
        "tests": (
            'test "movedLength reads live destination binding" {\n'
            "    assert movedLength() == 3\n"
            "}\n"
        ),
    },
    {
        "dir": "B07-unconstrained-and-return-hole",
        "meta": {
            "id": "B07",
            "bucket": "hole",
            "surfaces": ["code"],
            "maxTurns": 3,
            "features": ["BYN2365", "unconstrained hole"],
        },
        "prompt": (
            "Fill both `???` holes so `netTotal` computes `subtotal - discount` (clamped at `0` if negative) and returns it."
        ),
        "starter": (
            "public i64 netTotal(i64 subtotal, i64 discount) {\n"
            "    let diff = ???\n"
            "    return 0 if diff < 0\n"
            "    return ???\n"
            "}\n"
        ),
        "tests": (
            'test "netTotal subtracts discount and floors at zero" {\n'
            "    assert netTotal(100, discount: 25) == 75\n"
            "    assert netTotal(20, discount: 50) == 0\n"
            "}\n"
        ),
    },
    # --- BUCKET C: DIAGNOSTIC SELF-REPAIR (0.5.9 codes) ---
    {
        "dir": "C01-borrow-conflict",
        "meta": {
            "id": "C01",
            "bucket": "repair",
            "surfaces": ["code"],
            "maxTurns": 3,
            "expectedCodes": ["BYN3323"],
            "features": ["BYN3323", "related"],
        },
        "prompt": (
            "Fix the borrow conflict in `appendSum` so it appends the sum of existing elements to `xs` "
            "without mutating `xs` while a borrow of `xs` is live."
        ),
        "starter": (
            "public void appendSum(ref List<i64> xs) uses alloc {\n"
            "    let view = xs.span\n"
            "    var total = 0\n"
            "    for v in view {\n"
            "        total += v\n"
            "    }\n"
            "    xs.append(total)\n"
            "    let _ = view.length\n"
            "}\n"
        ),
        "tests": (
            'test "appendSum appends sum of prior elements" {\n'
            "    var List<i64> xs = [2, 3, 5]\n"
            "    appendSum(ref xs)\n"
            "    assert xs.length == 4\n"
            "    assert xs[3] == 10\n"
            "}\n"
        ),
    },
    {
        "dir": "C02-narrowing-ended",
        "meta": {
            "id": "C02",
            "bucket": "repair",
            "surfaces": ["code"],
            "maxTurns": 3,
            "expectedCodes": ["BYN2300"],
            "features": ["BYN2300", "related"],
        },
        "prompt": (
            "Fix `firstAndReset` so it reads the length of the taken list safely after `take()` ends the null narrowing on `items`."
        ),
        "starter": (
            "public i64 firstAndReset(ref List<i64>? items) {\n"
            "    return 0 if items is null\n"
            "    let taken = items.take()\n"
            "    return items.length + taken.length\n"
            "}\n"
        ),
        "tests": (
            'test "firstAndReset returns taken length and leaves items null" {\n'
            "    var List<i64>? xs = [1, 2, 3]\n"
            "    assert firstAndReset(ref xs) == 3\n"
            "    assert xs is null\n"
            "}\n"
        ),
    },
    {
        "dir": "C03-use-after-move",
        "meta": {
            "id": "C03",
            "bucket": "repair",
            "surfaces": ["code"],
            "maxTurns": 3,
            "expectedCodes": ["BYN3203"],
            "features": ["BYN3203", "related"],
        },
        "prompt": "Fix `countAfterMove` so it does not read the moved-from binding `a`.",
        "starter": (
            "public i64 countAfterMove() uses alloc {\n"
            "    let List<i64> a = [4, 5, 6]\n"
            "    let b = move a\n"
            "    return a.length + b.length\n"
            "}\n"
        ),
        "tests": (
            'test "countAfterMove returns valid length" {\n'
            "    assert countAfterMove() == 3\n"
            "}\n"
        ),
    },
    {
        "dir": "C04-particle-mismatch",
        "meta": {
            "id": "C04",
            "bucket": "repair",
            "surfaces": ["code"],
            "maxTurns": 3,
            "expectedCodes": ["BYN2501", "BYN5104"],
            "features": ["BYN2501", "BYN5104", "mismatch"],
        },
        "prompt": (
            "Fix the parameter label mismatches in `schedule` so it calls `book` with its declared particle labels."
        ),
        "starter": (
            "public i64 book(i64 parcelId, at i64 day, to i64 zone) {\n"
            "    return parcelId + day + zone\n"
            "}\n"
            "\n"
            "public i64 schedule(i64 id) {\n"
            "    return book(id, on: 12, zone: 4)\n"
            "}\n"
        ),
        "tests": (
            'test "schedule calls book with declared particles" {\n'
            "    assert schedule(100) == 116\n"
            "}\n"
        ),
    },
    {
        "dir": "C05-foreign-idioms",
        "meta": {
            "id": "C05",
            "bucket": "repair",
            "surfaces": ["code"],
            "maxTurns": 3,
            "expectedCodes": ["BYN2801", "BYN1801", "BYN1811"],
            "features": ["BYN2801", "BYN1801", "BYN1811", "List.select"],
        },
        "prompt": (
            "Fix the foreign idioms in `doubleAll` (`map`, trailing semicolons, parenthesized `if (...)`) "
            "to canonical Bayan 0.5.9."
        ),
        "starter": (
            "public List<i64> doubleAll(List<i64> xs) uses alloc {\n"
            "    if (xs.isEmpty) {\n"
            "        return [];\n"
            "    }\n"
            "    return xs.map(it * 2);\n"
            "}\n"
        ),
        "tests": (
            'test "doubleAll doubles each element" {\n'
            "    let List<i64> xs = [2, 5, 9]\n"
            "    let out = doubleAll(xs)\n"
            "    assert out.length == 3\n"
            "    assert out[0] == 4\n"
            "    assert out[1] == 10\n"
            "    assert out[2] == 18\n"
            "}\n"
        ),
    },
    {
        "dir": "C06-missing-effect",
        "meta": {
            "id": "C06",
            "bucket": "repair",
            "surfaces": ["code"],
            "maxTurns": 3,
            "expectedCodes": ["BYN6003"],
            "features": ["BYN6003", "uses"],
        },
        "prompt": (
            "Fix the missing effect declaration on `buildTag` so it compiles cleanly under Bayan's effect checker."
        ),
        "starter": (
            "public string buildTag(string prefix, i64 id) {\n"
            "    var buf = StrBuf(capacity: 32)\n"
            "    buf.append(prefix)\n"
            '    buf.append("-")\n'
            "    buf.append(id)\n"
            "    return buf.view.copy()\n"
            "}\n"
        ),
        "tests": (
            'test "buildTag formats prefix and id" {\n'
            '    assert buildTag("ord", id: 42) == "ord-42"\n'
            "}\n"
        ),
    },
    # --- BUCKET D: MIGRATION (D01-D02) ---
    {
        "dir": "D01-invoice-migration",
        "meta": {
            "id": "D01",
            "bucket": "migrate",
            "surfaces": ["code"],
            "maxTurns": 3,
            "features": ["dec", "struct", "fails"],
        },
        "prompt": (
            "Translate the following invoice snippet into idiomatic Bayan 0.5.9:\n"
            "- Define `public union error InvoiceError { empty }`.\n"
            "- Define `public struct InvoiceLine` with `public dec unitPrice`, `public i64 qty`, `public bool isTaxable`.\n"
            "- Define `public dec computeTotal(ReadOnlySpan<InvoiceLine> lines, dec taxRate) fails InvoiceError`:\n"
            "  - Fail `.empty` if `lines.isEmpty`.\n"
            "  - Sum `unitPrice * dec(qty)` across all lines; apply `1dec + taxRate` on taxable lines only; "
            "round final result with `.rounded(digits: 2)`.\n\n"
            "```csharp\n"
            "public decimal ComputeTotal(List<InvoiceLine> lines, decimal taxRate) {\n"
            '    if (lines.Count == 0) throw new InvalidOperationException("empty");\n'
            "    decimal total = 0m;\n"
            "    foreach (var l in lines) {\n"
            "        var sub = l.UnitPrice * l.Qty;\n"
            "        total += l.IsTaxable ? sub * (1m + taxRate) : sub;\n"
            "    }\n"
            "    return Math.Round(total, 2, MidpointRounding.AwayFromZero);\n"
            "}\n"
            "```"
        ),
        "tests": (
            'test "computeTotal matches decimal rounding semantics" {\n'
            "    let List<InvoiceLine> none = []\n"
            "    assert computeTotal(none, taxRate: 0.06dec) fails InvoiceError.empty\n"
            "    let InvoiceLine[2] lines = [\n"
            "        InvoiceLine { unitPrice: 10.00dec, qty: 2, isTaxable: true },\n"
            "        InvoiceLine { unitPrice: 5.00dec, qty: 1, isTaxable: false },\n"
            "    ]\n"
            "    assert computeTotal(lines, taxRate: 0.06dec) == 26.20dec\n"
            "}\n"
        ),
    },
    {
        "dir": "D02-rust-transfer",
        "meta": {
            "id": "D02",
            "bucket": "migrate",
            "surfaces": ["code"],
            "maxTurns": 3,
            "features": ["ref this", "fails", "defer failing"],
        },
        "prompt": (
            "Translate the following Rust logic into idiomatic Bayan 0.5.9:\n"
            "- Define `public union error VaultError { invalidAmount; overdrawn }`.\n"
            "- Define `public struct Vault` with `public i64 balance` and `public i64 failedAttempts = 0`.\n"
            "- Define `public void withdraw(ref this, i64 amount) fails VaultError` that uses `defer failing { failedAttempts += 1 }`, "
            "fails `.invalidAmount` if `amount <= 0`, fails `.overdrawn` if `amount > balance`, otherwise subtracts `amount` from `balance`.\n\n"
            "```rust\n"
            "pub fn withdraw(&mut self, amount: i64) -> Result<(), VaultError> {\n"
            "    if amount <= 0 { self.failed_attempts += 1; return Err(VaultError::InvalidAmount); }\n"
            "    if amount > self.balance { self.failed_attempts += 1; return Err(VaultError::Overdrawn); }\n"
            "    self.balance -= amount;\n"
            "    Ok(())\n"
            "}\n"
            "```"
        ),
        "tests": (
            'test "Vault.withdraw updates balance and counts failures" {\n'
            "    var v = Vault { balance: 100 }\n"
            "    try v.withdraw(40)\n"
            "    assert v.balance == 60\n"
            "    assert v.failedAttempts == 0\n"
            "    assert v.withdraw(0) fails VaultError.invalidAmount\n"
            "    assert v.withdraw(90) fails VaultError.overdrawn\n"
            "    assert v.balance == 60\n"
            "    assert v.failedAttempts == 2\n"
            "}\n"
        ),
    },
]


def main() -> int:
    parser = argparse.ArgumentParser(description="Materialize the 25 Spec 040 starter eval tasks.")
    parser.add_argument("--out", default="tmp/bayan-eval-starter/tasks", help="Output task directory.")
    args = parser.parse_args()

    root = Path(args.out)
    for task in TASKS:
        d = root / task["dir"]
        d.mkdir(parents=True, exist_ok=True)
        (d / "meta.json").write_text(json.dumps(task["meta"], indent=2) + "\n", encoding="utf-8")
        (d / "prompt.md").write_text(task["prompt"], encoding="utf-8")
        (d / "tests.byn").write_text(task["tests"], encoding="utf-8")
        if "starter" in task:
            (d / "starter.byn").write_text(task["starter"], encoding="utf-8")

    print(f"Created {len(TASKS)} starter tasks in {root}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
