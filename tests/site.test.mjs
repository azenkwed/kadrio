import test from "node:test";
import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import { createReadStream, readFileSync, statSync } from "node:fs";
import vm from "node:vm";

const site = new URL("../site/", import.meta.url);
const script = readFileSync(new URL("download.js", site), "utf8");
const detect = vm.runInNewContext(script + "\ndesktopOS");

test("recommend only desktop downloads", () => {
    for (const [platform, userAgent, result] of [
        ["Win32", "Windows NT 10.0", "windows"],
        ["MacIntel", "Macintosh", "macos"],
        ["Linux x86_64", "X11", "linux"],
        ["Linux armv8l", "Android", null],
        ["Linux i686", "X11", null],
        ["MacPPC", "Macintosh", null],
        ["Linux x86_64", "CrOS", null],
        ["iPhone", "iOS", null],
        ["", "", null],
    ]) assert.equal(detect({ platform, userAgent }), result);
    assert.equal(detect({ platform: "MacIntel", maxTouchPoints: 5 }), null);
    assert.equal(detect({ userAgentData: { platform: "Windows" } }), "windows");
    assert.equal(detect({ userAgentData: { platform: "Linux" }, platform: "Linux aarch64" }), null);
    assert.equal(detect({ userAgentData: { platform: "Chrome OS" }, platform: "Linux x86_64" }), null);
});

test("each OS offers its matching Basic and Pro builds with valid checksums", async () => {
    const html = readFileSync(new URL("index.html", site), "utf8");
    const version = "v" + html.match(/<!--version-->([0-9.]+)/)[1];
    assert.match(html, /href="builds\/SHA256SUMS"/);
    const manifest = readFileSync(new URL("builds/SHA256SUMS", site), "utf8").trim().split(/\r?\n/);
    const systems = { windows: "Windows", macos: "macOS", linux: "Linux" };
    const expected = [];
    const rows = [...html.matchAll(/data-os="(\w+)">([\s\S]*?)<\/div>\s*<a download([^]*?)<\/a>\s*<a download([^]*?)<\/a>/g)];
    assert.deepEqual(rows.map(row => row[1]).sort(), Object.keys(systems).sort());
    for (const [, os, , basic, pro] of rows) {
        for (const [edition, button] of [["basic", basic], ["pro", pro]]) {
            const path = button.match(/href="([^"]+)"/)[1];
            const extension = os === "windows" ? "zip" : "tar.gz";
            const file = os + "/kadrio-" + systems[os] + "-" + version + "-" + edition + "." + extension;
            assert.equal(path, "builds/" + file);
            const url = new URL(path, site);
            assert.ok(statSync(url).size > 1000000);
            const hash = createHash("sha256");
            for await (const chunk of createReadStream(url)) hash.update(chunk);
            expected.push(hash.digest("hex") + "  " + file);
        }
    }
    assert.deepEqual(manifest.sort(), expected.sort());
});
