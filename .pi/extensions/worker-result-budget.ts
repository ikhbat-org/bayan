import type { ExtensionAPI } from "@earendil-works/pi-coding-agent";
import type { AgentMessage } from "@earendil-works/pi-agent-core";

const limit = 12_000;
const marker = "\n\n[Oversized worker result shortened. Refer to the worker report or inspect its branch for details.]\n\n";

function shorten(message: AgentMessage): AgentMessage | undefined {
	if (message.role !== "custom" || message.customType !== "worker-result" ||
		typeof message.content !== "string" || message.content.length <= limit) return;

	// Keep the worker ID, result and branch near the head, and the diff summary and follow-up near the tail.
	// The renderer's details can contain a second copy of the oversized text, so don't retain them.
	const tail = 2_000;
	return {
		...message,
		content: message.content.slice(0, limit - marker.length - tail) + marker + message.content.slice(-tail),
		details: undefined,
	};
}

export default function (pi: ExtensionAPI) {
	pi.on("message_end", ({ message }) => {
		const replacement = shorten(message);
		if (replacement) return { message: replacement };
	});

	// Reports already stored by an older session can bypass message_end on replay.
	pi.on("context", ({ messages }) => {
		let changed = false;
		const bounded = messages.map((message) => {
			const replacement = shorten(message);
			if (replacement) changed = true;
			return replacement ?? message;
		});
		if (changed) return { messages: bounded };
	});
}
