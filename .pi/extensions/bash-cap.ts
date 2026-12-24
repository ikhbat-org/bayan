/** Lowers lean-output's bash result cap for this project. */
process.env.PI_LEAN_BASH_MAX ??= String(6 * 1024);

export default function () {}
