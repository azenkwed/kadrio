const menu = document.querySelector("#menu");
const nav = document.querySelector("#nav");
function navigation(open) {
    menu.setAttribute("aria-expanded", String(open));
    nav.classList.toggle("open", open);
}
menu.onclick = () => navigation(!nav.classList.contains("open"));
nav.onclick = () => navigation(false);

const player = document.querySelector("#player");
const audio = player.querySelector("audio");
const seek = player.querySelector("input");
const toggle = player.querySelector("#toggle");
const sound = player.querySelector("#sound");
const stamp = seconds => Math.floor(seconds / 60) + ":" + String(Math.floor(seconds % 60)).padStart(2, "0");

function refresh() {
    seek.value = audio.currentTime;
    seek.style.setProperty("--progress", (100 * audio.currentTime / seek.max) + "%");
    player.querySelector("time").textContent = stamp(audio.currentTime);
    seek.setAttribute("aria-valuetext", stamp(audio.currentTime));
}
function updateButtons() {
    toggle.querySelector("use").setAttribute("href", audio.paused ? "#play" : "#pause");
    toggle.setAttribute("aria-label", audio.paused ? "Play Alpine Glow" : "Pause Alpine Glow");
    sound.querySelector("use").setAttribute("href", audio.muted ? "#mute" : "#volume");
    sound.setAttribute("aria-label", audio.muted ? "Unmute" : "Mute");
}
audio.onloadedmetadata = () => {
    seek.max = audio.duration;
    player.querySelector("time:last-child").textContent = stamp(audio.duration);
};
audio.volume = 0.6;
audio.ontimeupdate = refresh;
audio.onplay = audio.onpause = audio.onvolumechange = updateButtons;
seek.oninput = () => { audio.currentTime = Number(seek.value); refresh(); };
toggle.onclick = player.querySelector(".art").onclick = async () => {
    const error = document.querySelector("#audio-error");
    error.textContent = "";
    if (!audio.paused) return audio.pause();
    try {
        await audio.play();
    } catch {
        error.textContent = "Audio preview unavailable.";
    }
};
sound.onclick = () => { audio.muted = !audio.muted; };
player.querySelector("#back").onclick = () => { audio.currentTime = Math.max(0, audio.currentTime - 5); };
player.querySelector("#forward").onclick = () => { audio.currentTime = Math.min(seek.max, audio.currentTime + 5); };
player.querySelector("#fullscreen").onclick = async () => {
    if (document.fullscreenElement) return document.exitFullscreen();
    if (document.fullscreenEnabled) {
        try {
            await player.requestFullscreen();
            return;
        } catch { /* Use the in-page view on restricted browsers. */ }
    }
    player.classList.toggle("enlarged");
};
document.addEventListener("keydown", event => {
    if (event.key === "Escape") {
        navigation(false);
        player.classList.remove("enlarged");
    }
});
