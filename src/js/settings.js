
// This version is shared by the phone's saved settings and the watch packet.
const displaySettingsKey = 10001;
const settingsStorageKey = "waking-dial-display-settings";
const settingsVersion = 3;
const evenWeeks = 1;
const oddWeeks = 2;
const layoutNames = ["Crossing", "Waking Dial", "The Bend (Inverse)"];
const defaultLayout = 1;

function validKanjiWeeks(mode) {
    return mode === evenWeeks || mode === oddWeeks;
}

function validDisplaySettings(settings) {
    return settings && settings.version === settingsVersion &&
        validKanjiWeeks(settings.kanjiWeeks) && Number.isInteger(settings.layout) &&
        settings.layout >= 0 && settings.layout < layoutNames.length && typeof settings.vacation === "boolean";
}

function savedDisplaySettings() {
    try {
        const settings = JSON.parse(localStorage.getItem(settingsStorageKey));
        if (validDisplaySettings(settings)) return settings;
        if (settings?.version === 2) {
            const updated = {...settings, version: settingsVersion, vacation: false};
            if (validDisplaySettings(updated)) return updated;
        }
        if (settings?.version === 1 && validKanjiWeeks(settings.kanjiWeeks)) {
            return {version: settingsVersion, kanjiWeeks: settings.kanjiWeeks, layout: defaultLayout, vacation: false};
        }
    } catch (error) {
        console.log("Waking Dial saved display settings unavailable");
    }
    return null;
}

function sendDisplaySettings(settings) {
    sendPhoneMessage(displaySettingsKey, [settingsVersion, settings.kanjiWeeks, settings.layout, Number(settings.vacation)]);
}

// Use a UTC surrogate for the local civil date so DST cannot change the count.
function displayWeek(date) {
    const dayMs = 86400000;
    const year = date.getFullYear();
    const civilDate = new Date(0);
    const today = civilDate.setUTCFullYear(year, date.getMonth(), date.getDate());
    function firstSunday(y) {
        const jan3 = new Date(0);
        jan3.setUTCFullYear(y, 0, 3);
        return jan3.getTime() - jan3.getUTCDay() * dayMs;
    }
    if (today >= firstSunday(year + 1)) return 1;
    const first = firstSunday(year);
    return 1 + Math.floor((today - (today < first ? firstSunday(year - 1) : first)) / (7 * dayMs));
}

Pebble.addEventListener("showConfiguration", () => {
    const settings = savedDisplaySettings();
    const kanjiWeeks = settings ? settings.kanjiWeeks : evenWeeks;
    const layout = settings ? settings.layout : defaultLayout;
    const layoutChoices = layoutNames.map((name, index) =>
        `<label><input type="radio" name="layout" value="${index}" ${index === layout ? "checked" : ""}> ${name}</label>`
    ).join("");
    const week = displayWeek(new Date());
    const parity = week % 2 ? "odd" : "even";
    const page = `<!doctype html>
<html lang="en">
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Waking Dial settings</title>
<style>
    :root { color-scheme: light dark; }
    body { font: 1rem system-ui, sans-serif; max-width: 32rem; margin: auto; padding: 1.25rem; }
    h1 { margin-top: 0; font-size: 1.5rem; }
    p { line-height: 1.5; }
    fieldset { border: 1px solid GrayText; border-radius: .5rem; margin: 0 0 1rem; padding: .5rem .75rem; }
    label { display: block; padding: .65rem 0; }
    button { font: inherit; margin-top: 1rem; min-height: 44px; padding: .5rem 1rem; }
</style>
<h1>Waking Dial</h1>
<p>This is <strong>week ${week}</strong> (${parity}). The week changes on Sunday.</p>
<form id="settings">
    <fieldset>
        <legend>Watchface layout</legend>
        ${layoutChoices}
    </fieldset>
    <fieldset>
        <legend>Show kanji in the weekday badge</legend>
        <label><input type="radio" name="weeks" value="${evenWeeks}" ${kanjiWeeks === evenWeeks ? "checked" : ""}> Even weeks</label>
        <label><input type="radio" name="weeks" value="${oddWeeks}" ${kanjiWeeks === oddWeeks ? "checked" : ""}> Odd weeks</label>
    </fieldset>
    <fieldset>
        <legend>Schedule</legend>
        <label><input type="checkbox" name="vacation" ${settings?.vacation ? "checked" : ""}> Vacation</label>
    </fieldset>
    <p>The other weeks use Latin letters.</p>
    <button type="submit">Save</button>
</form>
<script>
document.getElementById("settings").addEventListener("submit", function (event) {
    event.preventDefault();
    var weeks = document.querySelector("input[name=weeks]:checked");
    var layout = document.querySelector("input[name=layout]:checked");
    var settings = {version: ${settingsVersion}, kanjiWeeks: Number(weeks.value), layout: Number(layout.value), vacation: this.elements.vacation.checked};
    location.href = "pebblejs://close#" + encodeURIComponent(JSON.stringify(settings));
});
</script>`;
    Pebble.openURL("data:text/html;charset=utf-8," + encodeURIComponent(page));
});

Pebble.addEventListener("webviewclosed", event => {
    if (!event.response) return;
    let settings;
    try {
        settings = JSON.parse(decodeURIComponent(event.response));
    } catch (error) {
        return;
    }
    if (!validDisplaySettings(settings)) return;
    localStorage.setItem(settingsStorageKey, JSON.stringify(settings));
    sendDisplaySettings(settings);
});

Pebble.addEventListener("ready", () => {
    const settings = savedDisplaySettings();
    if (settings) sendDisplaySettings(settings);
});
