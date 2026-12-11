// Zig std float oracle for tools/float/check.byn (docs/float.md, F1). Test-only tool: built with the oracle zig pinned
// in docs/float.md (a master build containing ziglang/zig PR 37793), never with the build toolchain of .zig-version.
//
//   zig build-exe -O ReleaseSafe -lc tests/float/oracle/oracle.zig -femit-bin=tmp/float/oracle
//   ORACLE_MODE=gen ORACLE_SEED=1 ORACLE_N64=200000 ORACLE_N32=100000 tmp/float/oracle > tmp/float/zig-fmt.tsv
//   cut -f1,2 corpus.tsv | ORACLE_MODE=parse tmp/float/oracle > tmp/float/zig-parse.tsv
//
// gen   prints `fmt <type> <bits hex> <Zig's shortest {e} text>` for every binade +-2 ULP, then splitmix64 bits
//       (the generator of check.byn, so a seed names the same stream on both sides), nan bit patterns skipped.
// parse reads `<type> <text>` lines on stdin (texts that already passed Bayān's grammar: Zig also accepts `_`,
//       `inf`, hex and more, so it never judges what is accepted) and prints `parse <type> <text> <bits hex>`.
// Options come from the environment, not argv: std.process's argument API moves between Zig versions, getenv does not.
// Licence: Zig's std is MIT; this file only calls it.
const std = @import("std");

fn env(name: [*:0]const u8, default: u64) u64 {
    const p = std.c.getenv(name) orelse return default;
    return std.fmt.parseInt(u64, std.mem.span(p), 10) catch default;
}

fn out(bytes: []const u8) void {
    var rest = bytes;
    while (rest.len > 0) {
        const n = std.c.write(1, rest.ptr, rest.len);
        if (n <= 0) std.process.exit(3);
        rest = rest[@intCast(n)..];
    }
}

fn splitmix(state: *u64) u64 {
    state.* +%= 0x9E3779B97F4A7C15;
    var z = state.*;
    z = (z ^ (z >> 30)) *% 0xBF58476D1CE4E5B9;
    z = (z ^ (z >> 27)) *% 0x94D049BB133111EB;
    return z ^ (z >> 31);
}

fn emit64(bits: u64) void {
    if ((bits >> 52) & 0x7FF == 0x7FF and bits & 0xFFFFFFFFFFFFF != 0) return;
    const x: f64 = @bitCast(bits);
    var buf: [128]u8 = undefined;
    const s = std.fmt.bufPrint(&buf, "fmt\tf64\t{x:0>16}\t{e}\n", .{ bits, x }) catch unreachable;
    out(s);
}

fn emit32(bits: u32) void {
    if ((bits >> 23) & 0xFF == 0xFF and bits & 0x7FFFFF != 0) return;
    const x: f32 = @bitCast(bits);
    var buf: [128]u8 = undefined;
    const s = std.fmt.bufPrint(&buf, "fmt\tf32\t{x:0>8}\t{e}\n", .{ bits, x }) catch unreachable;
    out(s);
}

fn gen() void {
    const seed = env("ORACLE_SEED", 1);
    const n64 = env("ORACLE_N64", 200000);
    const n32 = env("ORACLE_N32", 100000);
    var e: u64 = 0;
    while (e < 0x7FF) : (e += 1) {
        const base = e << 52;
        for ([_]i64{ -2, -1, 0, 1, 2 }) |d| {
            if (d < 0 and base < @as(u64, @intCast(-d))) continue;
            emit64(@intCast(@as(i64, @intCast(base)) + d));
        }
    }
    var state = seed;
    var i: u64 = 0;
    while (i < n64) : (i += 1) emit64(splitmix(&state));
    var e32: u32 = 0;
    while (e32 < 0xFF) : (e32 += 1) {
        const base = e32 << 23;
        for ([_]i64{ -2, -1, 0, 1, 2 }) |d| {
            if (d < 0 and base < @as(u32, @intCast(-d))) continue;
            emit32(@intCast(@as(i64, base) + d));
        }
    }
    state = seed;
    i = 0;
    while (i < n32) : (i += 1) emit32(@truncate(splitmix(&state)));
}

fn parse() !void {
    const cap: usize = 256 << 20;
    const buf = try std.heap.page_allocator.alloc(u8, cap);
    var len: usize = 0;
    while (len < cap) {
        const n = std.c.read(0, buf[len..].ptr, cap - len);
        if (n <= 0) break;
        len += @intCast(n);
    }
    var lines = std.mem.splitScalar(u8, buf[0..len], '\n');
    const line_buf = try std.heap.page_allocator.alloc(u8, 200 << 10);
    while (lines.next()) |line| {
        if (line.len == 0 or line[0] == '#') continue;
        const tab = std.mem.indexOfScalar(u8, line, '\t') orelse continue;
        const ty = line[0..tab];
        var text = line[tab + 1 ..];
        if (std.mem.indexOfScalar(u8, text, '\t')) |t2| text = text[0..t2];
        if (std.mem.eql(u8, ty, "f32")) {
            const x = std.fmt.parseFloat(f32, text) catch continue;
            const bits: u32 = @bitCast(x);
            out(try std.fmt.bufPrint(line_buf, "parse\tf32\t{s}\t{x:0>8}\n", .{ text, bits }));
        } else {
            const x = std.fmt.parseFloat(f64, text) catch continue;
            const bits: u64 = @bitCast(x);
            out(try std.fmt.bufPrint(line_buf, "parse\tf64\t{s}\t{x:0>16}\n", .{ text, bits }));
        }
    }
}

pub fn main() !void {
    const mode = std.c.getenv("ORACLE_MODE") orelse {
        out("oracle: set ORACLE_MODE to gen or parse\n");
        std.process.exit(2);
    };
    const m = std.mem.span(mode);
    if (std.mem.eql(u8, m, "gen")) gen() else if (std.mem.eql(u8, m, "parse")) try parse() else std.process.exit(2);
}
