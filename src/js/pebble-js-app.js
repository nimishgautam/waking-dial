// Each reply replaces the watch's in-memory agenda. Coverage remains partial.
const snapshotKey = 10000;
const snapshotVersion = 3;
const titleBytesLimit = 32;
const snapshotMaxAgeSeconds = 2 * 3600;
const pendingMessages = new Map();
let sendingMessage = false;
const refreshKey = 10003;
let feedsStarted = false;

function feedSubscription(options) {
    let subscription;
    let generation = 0;
    let nextAttempt = 0;
    return () => {
        const now = Date.now();
        if (now < nextAttempt) return;
        nextAttempt = now + 45000;
        const id = ++generation;
        subscription?.unsubscribe();
        subscription = Pebble.subscribeToSource({
            ...options,
            onData: envelope => {
                if (id === generation) options.onData(envelope);
            },
            onError: error => {
                if (id !== generation) return;
                const code = error?.code;
                console.log("Waking Dial " + options.item + " source " + (code || "UNKNOWN"));
                if (code === "PERMISSION_DENIED" || code === "RATE_LIMITED") {
                    nextAttempt = Date.now() + 300000;
                }
                options.onError(error);
            },
        });
    };
}

function flushPhoneMessages() {
    if (sendingMessage || !pendingMessages.size) return;
    const [key, message] = pendingMessages.entries().next().value;
    sendingMessage = true;
    Pebble.sendAppMessage({[key]: message.bytes}, () => {
        if (pendingMessages.get(key) === message) pendingMessages.delete(key);
        sendingMessage = false;
        flushPhoneMessages();
    }, () => {
        if (pendingMessages.get(key) === message && --message.tries === 0) pendingMessages.delete(key);
        setTimeout(() => {
            sendingMessage = false;
            flushPhoneMessages();
        }, 1500);
    });
}

function sendPhoneMessage(key, bytes) {
    pendingMessages.set(key, {bytes, tries: 4});
    flushPhoneMessages();
}

function appendU32(bytes, value) {
    for (let shift = 0; shift < 32; shift += 8) bytes.push((value >>> shift) & 255);
}

function encodeTitle(text) {
    const bytes = [];
    for (const character of text.replace(/[\u0000-\u001f\u007f]/g, " ").trim() || "Event") {
        const code = character.codePointAt(0);
        const encoded = unescape(encodeURIComponent(code >= 0xd800 && code <= 0xdfff ? "?" : character));
        if (bytes.length + encoded.length > titleBytesLimit) break;
        for (let i = 0; i < encoded.length; ++i) bytes.push(encoded.charCodeAt(i));
    }
    return bytes;
}

function invalidateAgenda() {
    sendPhoneMessage(snapshotKey, [snapshotVersion, ...Array(15).fill(0)]);
}

function agendaDateKey(instant) {
    const date = new Date(instant * 1000);
    return date.getFullYear() * 10000 + (date.getMonth() + 1) * 100 + date.getDate();
}

function receiveAgenda(envelope) {
    if (!envelope || !Array.isArray(envelope.instances)) return;
    const now = Math.floor(Date.now() / 1000);
    const expiry = Number.isFinite(envelope.validUntilMs)
        ? Math.min(Math.floor(envelope.validUntilMs / 1000), now + snapshotMaxAgeSeconds)
        : now + 600;
    const items = envelope.instances
        .map(instance => classifyCalendarEvent((instance && instance.properties) || {}))
        .filter(item => !item.problem &&
            (item.kind === calendarKind.commitment || item.kind === calendarKind.window
                ? item.end > now : item.start >= now - now % 60))
        .sort((a, b) => a.start - b.start || a.end - b.end || a.kind - b.kind ||
            a.title.localeCompare(b.title));
    const details = items.slice(0, 12);
    const today = agendaDateKey(now);
    const omitted = items.slice(details.length).filter(item =>
        item.kind === calendarKind.commitment && agendaDateKey(item.start) === today);

    if (expiry <= now) return;
    console.log("Waking Dial calendar valid for " + (expiry - now) + "s");
    const bytes = [snapshotVersion, details.length];
    appendU32(bytes, expiry);
    appendU32(bytes, today);
    appendU32(bytes, omitted[0]?.start || 0);
    bytes.push(omitted.length, Number(envelope.instances.length < 50));
    for (const item of details) {
        const title = encodeTitle(item.title);
        bytes.push(item.kind, title.length);
        appendU32(bytes, item.start);
        appendU32(bytes, item.end);
        bytes.push(...title);
    }
    sendPhoneMessage(snapshotKey, bytes);
}

const refreshAgenda = feedSubscription({
    category: "calendar",
    item: "event",
    limit: 50,
    onData: receiveAgenda,
    onError: error => {
        if (error?.code === "PERMISSION_DENIED") invalidateAgenda();
    },
});

Pebble.addEventListener("ready", () => {
    if (feedsStarted || typeof Pebble.subscribeToSource !== "function") return;
    feedsStarted = true;
    refreshAgenda();
    refreshWeather();
    sendPhoneMessage(refreshKey, [0]);
});

Pebble.addEventListener("appmessage", event => {
    if (!feedsStarted) return;
    const requested = event.payload?.RefreshFeeds ?? event.payload?.[refreshKey];
    if (requested & 1) refreshAgenda();
    if (requested & 2) refreshWeather();
});
