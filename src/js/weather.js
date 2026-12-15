
// Condition codes are grouped to use the face's existing small weather glyphs.
const weatherKey = 10002;
const weatherVersion = 3;
const weatherScopeStorageKey = "waking-dial-weather-scope";
const weatherDaySeconds = 86400;
const weatherHours = 8;
const weatherHourSeconds = 3600;
const noTemperature = 65535;
const conditionCodes = new Map([
    ["sun", 1], ["partly_cloudy", 2], ["cloudy", 2],
    ["light_rain", 3], ["heavy_rain", 3], ["light_snow", 6],
    ["heavy_snow", 4], ["rain_and_snow", 5],
]);
let weatherLocationReady = false;
let weatherLocationId;
let latestWeather;

function encodeTemperature(value, unit) {
    if (!Number.isFinite(value) || (unit !== "°C" && unit !== "°F")) return noTemperature;
    const celsius = unit === "°F" ? (value - 32) * 5 / 9 : value;
    return celsius >= -100 && celsius <= 100 ? Math.round(celsius * 10) + 1000 : noTemperature;
}

function appendU16(bytes, value) {
    bytes.push(value & 255, value >>> 8);
}

function appendWeatherSeries(bytes, series, shape, now, missing, normalize, append) {
    const values = shape && shape.values;
    const valid = Array.isArray(values) && values.length &&
        Number.isSafeInteger(series.start) && series.start > 0 && series.start <= 0x7fffffff &&
        series.stepSec === weatherHourSeconds;
    const offset = valid ? Math.max(0, Math.floor((now - series.start) / weatherHourSeconds)) : 0;
    const start = valid && offset < values.length ? series.start + offset * weatherHourSeconds : 0;
    appendU32(bytes, start);
    let hasValue = false;
    for (let i = 0; i < weatherHours; ++i) {
        const sample = start ? normalize(values[offset + i], shape.unit) : missing;
        append(bytes, sample);
        if (sample !== missing) hasValue = true;
    }
    return hasValue;
}

function dailyIndex(series, start) {
    if (!Number.isSafeInteger(series?.start) || series.stepSec !== weatherDaySeconds) return -1;
    const delta = start - series.start;
    const index = Math.round(delta / weatherDaySeconds);
    return Math.abs(delta - index * weatherDaySeconds) <= 3600 ? index : -1;
}

function appendDailyWeather(bytes, properties, now) {
    const rises = properties.daily_sunrise?.series;
    const sets = properties.daily_sunset?.series;
    const lows = properties.daily_low?.series;
    const highs = properties.daily_high?.series;
    const offset = properties.utc_offset?.numericValue?.value;
    const localNow = now + offset * 60;
    const startFromOffset = Number.isSafeInteger(offset) && Math.abs(offset) <= 14 * 60
        ? now - localNow % weatherDaySeconds : 0;
    const dayStart = startFromOffset || [rises?.start, sets?.start, lows?.start, highs?.start]
        .find(start => Number.isSafeInteger(start) && start <= now && now - start < weatherDaySeconds) || 0;
    appendU32(bytes, dayStart);
    for (let day = 0; day < 2; ++day) {
        const start = dayStart + day * weatherDaySeconds;
        const rise = day === 0 ? properties.sunrise?.timestamp?.value : undefined;
        const set = day === 0 ? properties.sunset?.timestamp?.value : undefined;
        const sunUp = rise ?? rises?.timestamp?.values?.[dailyIndex(rises, start)];
        const sunDown = set ?? sets?.timestamp?.values?.[dailyIndex(sets, start)];
        // The minute offset can change across DST. Keep the provider's actual instants.
        const valid = dayStart && Number.isSafeInteger(sunUp) && Number.isSafeInteger(sunDown) &&
            start - 3600 <= sunUp && sunUp < sunDown && sunDown < start + weatherDaySeconds + 3600;
        appendU32(bytes, valid ? sunUp : 0);
        appendU32(bytes, valid ? sunDown : 0);
    }
    const low = encodeTemperature(lows?.numericValue?.values?.[dailyIndex(lows, dayStart)],
        lows?.numericValue?.unit);
    const high = encodeTemperature(highs?.numericValue?.values?.[dailyIndex(highs, dayStart)],
        highs?.numericValue?.unit);
    const center = dayStart ? new Date((startFromOffset ? localNow : dayStart + 43200) * 1000) : null;
    const dateKey = center ? center.getUTCFullYear() * 10000 +
        (center.getUTCMonth() + 1) * 100 + center.getUTCDate() : 0;
    appendU32(bytes, dateKey);
    appendU16(bytes, low);
    appendU16(bytes, high);
}

function weatherPacket(properties, expiry, now) {
    const bytes = [weatherVersion];
    appendU32(bytes, expiry);
    const current = properties.temperature?.numericValue;
    const currentTemperature = encodeTemperature(current?.value, current?.unit);
    appendU16(bytes, currentTemperature);
    const condition = properties.condition_code;
    const currentCondition = conditionCodes.get(condition?.longText?.text ?? condition?.shortText?.text) || 0;
    bytes.push(currentCondition);
    const temperatures = properties.hourly_temperature?.series;
    const hasTemperatures = appendWeatherSeries(bytes, temperatures, temperatures?.numericValue, now,
        noTemperature, encodeTemperature, appendU16);
    const conditions = properties.hourly_condition_code?.series;
    const text = Array.isArray(conditions?.longText?.values) ? conditions.longText : conditions?.shortText;
    const hasConditions = appendWeatherSeries(bytes, conditions, text, now, 0,
        code => conditionCodes.get(code) || 0, (packet, code) => packet.push(code));
    appendDailyWeather(bytes, properties, now);
    const hasDaily = bytes.slice(44, 60).some(Boolean) ||
        (bytes[64] !== 255 || bytes[65] !== 255) && (bytes[66] !== 255 || bytes[67] !== 255);
    if (expiry && currentTemperature === noTemperature && !currentCondition &&
        !hasTemperatures && !hasConditions && !hasDaily) return null;
    return bytes;
}

function clearWeather() {
    sendPhoneMessage(weatherKey, weatherPacket({}, 0, 0));
}

function rememberWeatherScope(id) {
    if (typeof id !== "string" || !id) return;
    // Compare the provider's opaque ID without recording it or the place name.
    let hash = 2166136261;
    for (let i = 0; i < id.length; ++i) hash = Math.imul(hash ^ id.charCodeAt(i), 16777619);
    const scope = String(hash >>> 0);
    try {
        const previous = localStorage.getItem(weatherScopeStorageKey);
        if (previous && previous !== scope) clearWeather();
        if (previous !== scope) localStorage.setItem(weatherScopeStorageKey, scope);
    } catch (error) {
        console.log("Waking Dial weather scope storage unavailable");
    }
}

function publishWeather() {
    if (!latestWeather || !weatherLocationReady) return;
    const {envelope, receivedAt} = latestWeather;
    const instances = envelope.instances;
    const location = weatherLocationId
        ? instances.find(instance => instance?.instanceId === weatherLocationId)
        : instances[0];
    const maxExpiry = receivedAt + 2 * weatherHourSeconds;
    const expiry = Number.isFinite(envelope.validUntilMs)
        ? Math.min(Math.floor(envelope.validUntilMs / 1000), maxExpiry)
        : receivedAt + 900;
    const now = Math.floor(Date.now() / 1000);
    if (!location) return;
    rememberWeatherScope(location.instanceId);
    if (!location.properties || expiry <= now) return;
    const bytes = weatherPacket(location.properties, expiry, now);
    if (!bytes) return;
    console.log("Waking Dial weather valid for " + (expiry - now) + "s");
    sendPhoneMessage(weatherKey, bytes);
}

function onWeatherError(error) {
    if (error?.code !== "PERMISSION_DENIED") return;
    latestWeather = undefined;
    clearWeather();
}

const refreshWeatherLocation = feedSubscription({
    category: "preferences",
    item: "weather_location",
    properties: ["name"],
    limit: 1,
    onData: envelope => {
        if (!Array.isArray(envelope?.instances)) return;
        const locationId = envelope.instances[0]?.instanceId;
        if (weatherLocationReady && weatherLocationId === locationId) return;
        if (locationId) {
            rememberWeatherScope(locationId);
        } else if (weatherLocationReady && weatherLocationId) {
            clearWeather();
        }
        weatherLocationId = locationId;
        weatherLocationReady = true;
        publishWeather();
    },
    onError: error => {
        onWeatherError(error);
        if (error?.code === "PLUGIN_UNAVAILABLE" || error?.code === "INVALID_REQUEST") {
            if (weatherLocationReady) return;
            weatherLocationReady = true;
            publishWeather();
        }
    },
});

const refreshWeatherForecast = feedSubscription({
    category: "weather",
    item: "location",
    properties: ["temperature", "condition_code", "hourly_temperature", "hourly_condition_code",
        "daily_low", "daily_high", "utc_offset", "sunrise", "sunset", "daily_sunrise", "daily_sunset"],
    onData: envelope => {
        if (!Array.isArray(envelope?.instances)) return;
        latestWeather = {envelope, receivedAt: Math.floor(Date.now() / 1000)};
        publishWeather();
    },
    onError: onWeatherError,
});

function refreshWeather() {
    refreshWeatherLocation();
    refreshWeatherForecast();
}
