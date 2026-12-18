// Numbers in the interface's language (change add-health-center, design D5,
// spec health-center/language-and-accessibility): "2,5 GB" in Vietnamese,
// "2.5 GB" in English. Sizes use 1024 steps, as the Task Manager does.

import {loadTimeData} from 'chrome://resources/js/load_time_data.js';

const KB = 1024;
const MB = KB * 1024;
const GB = MB * 1024;

// Between a number and its unit: a space that does not break, so that
// "62,7 GB" never splits across two lines.
const UNIT_SPACE = '\u00a0';

const formats = new Map();

// A number with at most `digits` digits after the decimal mark.
export function formatNumber(value, digits = 0) {
  const language = loadTimeData.getString('language');
  const key = `${language}/${digits}`;
  if (!formats.has(key)) {
    formats.set(key, new Intl.NumberFormat(language, {
      maximumFractionDigits: digits,
    }));
  }
  return formats.get(key).format(value);
}

// A size in bytes: one decimal in GB, none below.
export function formatBytes(bytes) {
  if (bytes >= GB) {
    return `${formatNumber(bytes / GB, 1)}${UNIT_SPACE}GB`;
  }
  if (bytes >= MB) {
    return `${formatNumber(bytes / MB)}${UNIT_SPACE}MB`;
  }
  if (bytes >= KB) {
    return `${formatNumber(bytes / KB)}${UNIT_SPACE}KB`;
  }
  return `${formatNumber(bytes)}${UNIT_SPACE}B`;
}

export function formatSpeed(bytesPerSecond) {
  return `${formatBytes(bytesPerSecond)}/s`;
}

// A percent: one decimal under 10, so that a small use does not read 0%.
export function formatPercent(percent) {
  const language = loadTimeData.getString('language');
  const digits = percent > 0 && percent < 10 ? 1 : 0;
  return new Intl.NumberFormat(language, {
           style: 'percent',
           maximumFractionDigits: digits,
         })
      .format(percent / 100);
}

// A battery time, in hours and minutes.
export function formatMinutes(minutes) {
  const hours = Math.floor(minutes / 60);
  const rest = minutes % 60;
  return hours > 0 ?
      loadTimeData.getStringF(
          'hoursMinutes', formatNumber(hours), formatNumber(rest)) :
      loadTimeData.getStringF('minutes', formatNumber(rest));
}
