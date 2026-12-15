const calendarKind = {commitment: 0, point: 1, window: 2, departure: 3};

function cueTag(text) {
    const candidate = text.trim();
    if (!/^\[(point|window|leave)\b/.test(candidate)) return null;
    const tag = /^\[(point|window|leave=\d{1,3})\]$/.exec(candidate);
    if (!tag) return "invalid";
    if (!tag[1].startsWith("leave=")) return tag[1];
    const buffer = Number(tag[1].slice(6));
    return buffer <= 180 ? "leave=" + buffer : "invalid";
}

function eventInstant(property) {
    const value = property && property.timestamp && property.timestamp.value;
    return Number.isSafeInteger(value) && value > 0 && value <= 0x7fffffff ? value : null;
}

function calendarTitle(properties) {
    const name = properties.name || {};
    for (const shape of [name.longText, name.shortText]) {
        if (shape && typeof shape.text === "string" && shape.text.trim()) return shape.text.trim();
    }
    return "";
}

function classifyCalendarEvent(properties) {
    const title = calendarTitle(properties);
    const description = (properties.description || {}).longText;
    const notes = description && typeof description.text === "string" ? description.text : "";
    const line = notes.split(/\r?\n/).find(part => part.trim()) || "";
    const tag = cueTag(line);
    if (tag === "invalid") return {problem: "invalid tag"};
    if ((properties.all_day || {}).boolean?.value === true) return {problem: "all-day, excluded"};

    const start = eventInstant(properties.starts_at);
    const end = eventInstant(properties.ends_at);
    if (start === null) return {problem: "missing start"};
    if (tag === "point") return {title: title || "Reminder", kind: calendarKind.point, start, end: start};
    if (tag && tag.startsWith("leave=")) {
        const leaveBy = start - 60 * Number(tag.slice(6));
        if (leaveBy <= 0) return {problem: "invalid leave-by"};
        return {title: title || "Departure", kind: calendarKind.departure, start: leaveBy, end: start};
    }
    if (end === null || end <= start) return {problem: "unknown or invalid duration"};
    if (tag === "window") return {title: title || "Window", kind: calendarKind.window, start, end};
    return {title: title || "Busy", kind: calendarKind.commitment, start, end};
}
