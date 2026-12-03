.pragma library

// "1:05", "12:00", "1:02:03"
function format(ms) {
    const s = Math.floor(Math.max(0, ms) / 1000);
    const two = n => (n < 10 ? "0" : "") + n;
    if (s >= 3600)
        return Math.floor(s / 3600) + ":" + two(Math.floor(s / 60) % 60) + ":" + two(s % 60);
    return Math.floor(s / 60) + ":" + two(s % 60);
}
