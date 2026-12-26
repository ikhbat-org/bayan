// Run with node --test .pi/tests/worker-result-budget.test.mjs (Node 22.18+).
import assert from "node:assert/strict";
import { test } from "node:test";
import register from "../extensions/worker-result-budget.ts";

const handlers = {};
register({ on: (name, handler) => { handlers[name] = handler; } });

const report = {
	role: "custom",
	customType: "worker-result",
	content: "[background worker finished, READY to land]\nworker lead-example\n" +
		"rename output\n".repeat(195_000) + "\n36017 files changed\nFollow up with lead-example",
	details: { notes: ["x".repeat(2_700_000)] },
	display: true,
	timestamp: 0,
};

function checkBounded(message) {
	assert.equal(message.content.length, 12_000);
	assert.match(message.content, /^\[background worker finished, READY to land\]\nworker lead-example/);
	assert.match(message.content, /Oversized worker result shortened/);
	assert.match(message.content, /36017 files changed\nFollow up with lead-example$/);
	assert.equal(message.details, undefined);
	assert.equal(message.customType, report.customType);
	assert.equal(message.display, report.display);
}

test("bounds oversized worker results on delivery", () => {
	checkBounded(handlers.message_end({ message: report }).message);
	assert.ok(report.content.length > 2_700_000);
});

test("bounds saved oversized results without changing other messages or the source", () => {
	const user = { role: "user", content: "keep me" };
	const ordinary = { ...report, content: "x".repeat(12_000), details: { ready: true } };
	const result = handlers.context({ messages: [user, report, ordinary] });
	assert.equal(result.messages[0], user);
	checkBounded(result.messages[1]);
	assert.equal(result.messages[2], ordinary);
	assert.ok(report.details.notes[0].length > 12_000);
	assert.equal(handlers.context({ messages: [user, ordinary] }), undefined);
	assert.equal(handlers.message_end({ message: { ...report, customType: "other" } }), undefined);
});
