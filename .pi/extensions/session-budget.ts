/**
 * One task per session: past LIMIT context tokens, tell the model to write the handoff and tell the
 * owner to start a new session. Repeats every STEP tokens. Also lowers lean-output's bash cap.
 */
const LIMIT = 90_000;
const STEP = 15_000;
process.env.PI_LEAN_BASH_MAX ??= String(6 * 1024);

export default function (pi: any) {
	let next = LIMIT;
	for (const ev of ["session_start", "session_compact", "session_tree"]) pi.on(ev, () => void (next = LIMIT));

	pi.on("before_agent_start", (_event: any, ctx: any) => {
		const tokens = ctx.getContextUsage()?.tokens;
		if (tokens == null || tokens < next) return;
		next = tokens + STEP;
		const k = Math.round(tokens / 1000);
		if (ctx.hasUI) ctx.ui.notify(`Context ${k}k: finish this task, then /new (handoff: work/status/current.md)`, "warning");
		return {
			message: {
				customType: "session-budget",
				display: true,
				content: `[session-budget] Context is ${k}k tokens. Finish the current step, write "## Handoff" in work/status/current.md (goal, state, next step, files, traps; under 40 lines), and tell the owner to start a new session with /new. Do not start another task here.`,
			},
		};
	});
}
