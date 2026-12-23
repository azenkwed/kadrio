// Browser hints stay local. Keep every manual link usable without JavaScript.
function desktopOS({ userAgent = "", userAgentData, platform = "", maxTouchPoints = 0 }) {
    const hint = userAgentData?.platform || platform;
    const identity = hint + " " + platform + " " + userAgent;
    if (userAgentData?.mobile || /Android|iPhone|iPad|iPod|Mobile|CrOS|Chrome OS/i.test(identity)
        || (/Mac/i.test(hint) && maxTouchPoints > 1)) return null;
    if (/Windows|Win32|Win64/i.test(identity)) return "windows";
    if (/MacPPC|PowerPC/i.test(identity)) return null;
    if (/Macintosh|MacIntel|macOS/i.test(identity)) return "macos";
    if (/Linux/i.test(identity) && !/arm|aarch64|i[3-6]86|riscv|ppc|s390/i.test(identity)) return "linux";
    return null;
}

if (typeof document !== "undefined") {
    const os = desktopOS(navigator);
    const platform = document.querySelector('[data-os="' + os + '"]');
    if (platform) {
        const primary = document.querySelector("#primary");
        platform.classList.add("current");
        primary.href = platform.querySelector("a").href;
        primary.download = "";
        const name = platform.querySelector("h3").textContent;
        primary.querySelector("span").textContent = "Download for " + name;
        const architecture = os === "macos" ? "Apple silicon" : "x64";
        primary.setAttribute("aria-label", "Download Kadrio Basic for " + name + " " + architecture);
        if (os === "macos") primary.querySelector("span").textContent += " · " + architecture;
    } else {
        document.querySelector("#other").hidden = true;
    }
}
