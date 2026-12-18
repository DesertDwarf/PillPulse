var keys = require('message_keys');

const APP_VERSION = '1.4.1';

var STORAGE_KEY = 'pillpulse_config_v1';
var PIN_IDS_STORAGE_KEY = 'pillpulse_timeline_pin_ids_v1';
var TIMELINE_API_URL = 'https://timeline-api.rebble.io/v1/user/pins/';

function getDefaultConfig() {
  return {
    settings: {
      alarmType: 0,       // 0 = Repeating 14s alarm, 1 = Single buzz
      autoSnooze: true,   // true = auto-snooze if missed
      snoozeMins: 15,     // 5, 10, 15, 20, 30, 60
      privacyMode: false, // false = show med name, true = "Medication Due"
      timelinePins: false, // opt-in: push upcoming doses to Pebble Timeline (phone-side only)
      maxAutoSnooze: 6,   // safety cap
      darkMode: true,     // Dark theme by default (watch + config page)
      btnUp: 0,           // Alert buttons, default: Top = Snooze (0)
      btnSelect: 1,       // Middle = Skip (1)
      btnDown: 2          // Bottom = Dismiss / Taken (2)
    },
    takers: [
      { id: 0, name: 'Me' }
    ],
    meds: []
  };
}

function truncateUtf8(str, maxBytes) {
  var s = String(str == null ? '' : str);
  var bytes = 0;
  var out = '';
  for (var i = 0; i < s.length; i++) {
    var code = s.charCodeAt(i);
    var charLen = 1;
    var nextChar = '';
    if (code >= 0xD800 && code <= 0xDBFF && i + 1 < s.length) {
      var low = s.charCodeAt(i + 1);
      if (low >= 0xDC00 && low <= 0xDFFF) {
        charLen = 4;
        nextChar = s.charAt(i) + s.charAt(i + 1);
        i++;
      } else {
        continue;
      }
    } else if (code >= 0xDC00 && code <= 0xDFFF) {
      continue;
    } else if (code <= 0x7F) {
      charLen = 1;
      nextChar = s.charAt(i);
    } else if (code <= 0x7FF) {
      charLen = 2;
      nextChar = s.charAt(i);
    } else {
      charLen = 3;
      nextChar = s.charAt(i);
    }
    if (bytes + charLen > maxBytes) break;
    out += nextChar;
    bytes += charLen;
  }
  return out;
}

function normalizeConfig(cfg) {
  var d = getDefaultConfig();
  if (!cfg || typeof cfg !== 'object') return d;
  var s = cfg.settings || {};
  cfg.settings = {
    alarmType: s.alarmType ? 1 : 0,
    autoSnooze: (typeof s.autoSnooze === 'undefined') ? true : !!s.autoSnooze,
    snoozeMins: parseInt(s.snoozeMins, 10) || 15,
    privacyMode: !!s.privacyMode,
    timelinePins: s.timelinePins === true,
    maxAutoSnooze: parseInt(s.maxAutoSnooze, 10) || 6,
    darkMode: (typeof s.darkMode === 'undefined') ? true : !!s.darkMode
  };
  var btns = sanitizeButtons(s.btnUp, s.btnSelect, s.btnDown);
  cfg.settings.btnUp = btns[0];
  cfg.settings.btnSelect = btns[1];
  cfg.settings.btnDown = btns[2];
  return finishNormalize(cfg, d);
}

function sanitizeButtons(u, m, d) {
  var a = [parseInt(u, 10), parseInt(m, 10), parseInt(d, 10)];
  var ok = a.every(function(v) { return v === 0 || v === 1 || v === 2; }) &&
           a[0] !== a[1] && a[0] !== a[2] && a[1] !== a[2];
  return ok ? a : [0, 1, 2];
}

function finishNormalize(cfg, d) {
  if (!Array.isArray(cfg.takers) || cfg.takers.length === 0) cfg.takers = d.takers;
  cfg.takers = cfg.takers.slice(0, 6);
  if (!Array.isArray(cfg.meds)) cfg.meds = [];
  cfg.meds = cfg.meds.slice(0, 16);
  return cfg;
}

function loadConfig() {
  try {
    var raw = localStorage.getItem(STORAGE_KEY);
    if (raw) return normalizeConfig(JSON.parse(raw));
  } catch (e) {
    console.log('PillPulse: Failed to load config: ' + e);
  }
  return getDefaultConfig();
}

function saveConfig(cfg) {
  try {
    localStorage.setItem(STORAGE_KEY, JSON.stringify(cfg));
  } catch (e) {
    console.log('PillPulse: Failed to save config: ' + e);
  }
}

function loadSavedPinIds() {
  try {
    var raw = localStorage.getItem(PIN_IDS_STORAGE_KEY);
    if (raw) {
      var parsed = JSON.parse(raw);
      if (Array.isArray(parsed)) return parsed;
    }
  } catch (e) {
    console.log('PillPulse: Failed to load pin IDs: ' + e);
  }
  return [];
}

function savePinIds(ids) {
  try {
    localStorage.setItem(PIN_IDS_STORAGE_KEY, JSON.stringify(ids || []));
  } catch (e) {
    console.log('PillPulse: Failed to save pin IDs: ' + e);
  }
}

function sendMessageQueue(queue, idx) {
  if (idx >= queue.length) {
    console.log('PillPulse: Config sync complete (' + queue.length + ' messages).');
    return;
  }
  var item = queue[idx];
  Pebble.sendAppMessage(
    item.payload,
    function() { sendMessageQueue(queue, idx + 1); },
    function(e) {
      console.log('PillPulse: AppMessage NACK at step ' + idx + ': ' + JSON.stringify(e));
      if (item.retries < 2) {
        item.retries++;
        setTimeout(function() { sendMessageQueue(queue, idx); }, 250);
      } else {
        console.log('PillPulse: Aborting config sync at step ' + idx + ' after retries (COMMIT not sent).');
      }
    }
  );
}

function syncConfigToWatch(cfg) {
  var queue = [];
  var takers = (cfg.takers && cfg.takers.length > 0) ? cfg.takers.slice(0, 6) : [{ id: 0, name: 'Me' }];
  var takerNames = takers.map(function(t) {
    return truncateUtf8(String(t.name || 'Person').replace(/\|/g, ' '), 15);
  }).join('|');

  var settingsPayload = {};
  settingsPayload[keys.MSG_TYPE] = 1;
  settingsPayload[keys.ALARM_TYPE] = cfg.settings.alarmType ? 1 : 0;
  settingsPayload[keys.AUTO_SNOOZE] = cfg.settings.autoSnooze ? 1 : 0;
  settingsPayload[keys.SNOOZE_MINS] = parseInt(cfg.settings.snoozeMins, 10) || 15;
  settingsPayload[keys.PRIVACY_MODE] = cfg.settings.privacyMode ? 1 : 0;
  settingsPayload[keys.MAX_AUTO_SNOOZE] = parseInt(cfg.settings.maxAutoSnooze, 10) || 6;
  settingsPayload[keys.DARK_MODE] = cfg.settings.darkMode === false ? 0 : 1;
  var btnMap = sanitizeButtons(cfg.settings.btnUp, cfg.settings.btnSelect, cfg.settings.btnDown);
  settingsPayload[keys.BTN_UP] = btnMap[0];
  settingsPayload[keys.BTN_SELECT] = btnMap[1];
  settingsPayload[keys.BTN_DOWN] = btnMap[2];
  settingsPayload[keys.NUM_TAKERS] = takers.length;
  settingsPayload[keys.TAKER_NAMES] = takerNames;
  queue.push({ payload: settingsPayload, retries: 0 });

  var meds = (cfg.meds || []).slice(0, 16);
  for (var i = 0; i < meds.length; i++) {
    var m = meds[i];
    var timesCsv = (Array.isArray(m.dailyMinutes) && m.dailyMinutes.length > 0) ? m.dailyMinutes.slice(0, 4).join(',') : '480';
    var medPayload = {};
    medPayload[keys.MSG_TYPE] = 2;
    medPayload[keys.MED_INDEX] = i;
    medPayload[keys.MED_ID] = parseInt(m.id, 10) || (i + 1);
    medPayload[keys.MED_ACTIVE] = m.active === false ? 0 : 1;
    medPayload[keys.MED_NAME] = truncateUtf8(String(m.name || 'Medication'), 23);
    medPayload[keys.MED_TAKER_ID] = parseInt(m.takerId, 10) || 0;
    medPayload[keys.MED_SHAPE] = parseInt(m.shape, 10) || 0;
    medPayload[keys.MED_COLOR] = parseInt(m.color, 10) || 0;
    medPayload[keys.MED_SCHED_TYPE] = parseInt(m.scheduleType, 10) || 0;
    medPayload[keys.MED_TIMES] = timesCsv;
    medPayload[keys.MED_INTERVAL_MINS] = parseInt(m.intervalMinutes, 10) || 480;
    queue.push({ payload: medPayload, retries: 0 });
  }

  var commitPayload = {};
  commitPayload[keys.MSG_TYPE] = 3;
  commitPayload[keys.NUM_MEDS] = meds.length;
  queue.push({ payload: commitPayload, retries: 0 });

  sendMessageQueue(queue, 0);
}

function sendTimelineRequest(method, pinId, token, body) {
  try {
    var xhr = new XMLHttpRequest();
    xhr.open(method, TIMELINE_API_URL + encodeURIComponent(pinId), true);
    if (body) xhr.setRequestHeader('Content-Type', 'application/json');
    xhr.setRequestHeader('X-User-Token', token);
    xhr.onload = function() {
      if (xhr.status >= 400) {
        console.log('PillPulse: Timeline ' + method + ' ' + pinId + ' failed (' + xhr.status + ')');
      }
    };
    xhr.onerror = function() {
      console.log('PillPulse: Timeline ' + method + ' ' + pinId + ' network error');
    };
    xhr.send(body || null);
  } catch (err) {
    console.log('PillPulse: Timeline pin error (non-fatal): ' + err);
  }
}

function pushTimelinePins(cfg) {
  var enabled = !!(cfg && cfg.settings && cfg.settings.timelinePins === true);
  var prevIds = loadSavedPinIds();

  // Opt-in only: never request a Timeline token if Timeline Pins is OFF and no prior pins were pushed.
  if (!enabled && prevIds.length === 0) return;
  if (!Pebble || typeof Pebble.getTimelineToken !== 'function') return;

  Pebble.getTimelineToken(
    function(token) {
      if (!token) return;
      if (!enabled) {
        for (var d = 0; d < prevIds.length; d++) {
          sendTimelineRequest('DELETE', prevIds[d], token, null);
        }
        savePinIds([]);
        return;
      }

      var meds = (cfg.meds || []).slice(0, 16);
      var privacy = !!(cfg.settings && cfg.settings.privacyMode);
      var multiUser = (cfg.takers && cfg.takers.length > 1);
      var now = new Date();
      var activeIds = [];

      for (var i = 0; i < meds.length; i++) {
        var m = meds[i];
        if (m.active === false) continue;
        var nextDate = null;
        if ((parseInt(m.scheduleType, 10) || 0) === 1) {
          var ivMins = parseInt(m.intervalMinutes, 10) || 480;
          nextDate = new Date(now.getTime() + ivMins * 60000);
        } else {
          var times = Array.isArray(m.dailyMinutes) ? m.dailyMinutes.slice().sort(function(a, b) { return a - b; }) : [480];
          for (var t = 0; t < times.length; t++) {
            var cand = new Date(now.getFullYear(), now.getMonth(), now.getDate(), Math.floor(times[t] / 60), times[t] % 60, 0);
            if (cand.getTime() > now.getTime() + 60000) { nextDate = cand; break; }
          }
          if (!nextDate && times.length > 0) {
            nextDate = new Date(now.getFullYear(), now.getMonth(), now.getDate() + 1, Math.floor(times[0] / 60), times[0] % 60, 0);
          }
        }
        if (!nextDate) continue;

        var title = privacy ? 'Medication Due' : String(m.name || 'Medication');
        var subtitle = 'PillPulse Reminder';
        if (!privacy && multiUser) {
          var taker = cfg.takers[m.takerId || 0];
          if (taker && taker.name) subtitle = 'For ' + taker.name;
        }
        var pinId = 'pillpulse-med-' + (m.id || (i + 1));
        activeIds.push(pinId);
        var pin = {
          id: pinId,
          time: nextDate.toISOString(),
          layout: { type: 'genericPin', title: title, subtitle: subtitle, tinyIcon: 'system://images/NOTIFICATION_REMINDER' }
        };
        sendTimelineRequest('PUT', pinId, token, JSON.stringify(pin));
      }

      // Delete any stale pins for removed or disabled meds
      for (var p = 0; p < prevIds.length; p++) {
        if (activeIds.indexOf(prevIds[p]) === -1) {
          sendTimelineRequest('DELETE', prevIds[p], token, null);
        }
      }
      savePinIds(activeIds);
    },
    function(err) {
      console.log('PillPulse: No Timeline token available (offline or unsupported): ' + err);
    }
  );
}

function getPayloadValue(payload, keyName) {
  if (!payload) return undefined;
  if (typeof payload[keyName] !== 'undefined') return payload[keyName];
  var numKey = keys[keyName];
  if (typeof numKey !== 'undefined' && typeof payload[numKey] !== 'undefined') return payload[numKey];
  if (typeof numKey !== 'undefined' && typeof payload[String(numKey)] !== 'undefined') return payload[String(numKey)];
  return undefined;
}

function applyWatchSettingsPayload(payload) {
  var msgType = getPayloadValue(payload, 'MSG_TYPE');
  if (msgType !== 4) return;
  var cfg = loadConfig();
  var v;
  if (typeof (v = getPayloadValue(payload, 'DARK_MODE')) !== 'undefined') {
    cfg.settings.darkMode = !!v;
  }
  if (typeof (v = getPayloadValue(payload, 'ALARM_TYPE')) !== 'undefined') {
    cfg.settings.alarmType = v ? 1 : 0;
  }
  if (typeof (v = getPayloadValue(payload, 'AUTO_SNOOZE')) !== 'undefined') {
    cfg.settings.autoSnooze = !!v;
  }
  if (typeof (v = getPayloadValue(payload, 'SNOOZE_MINS')) !== 'undefined') {
    var sm = parseInt(v, 10);
    if (sm >= 1 && sm <= 120) cfg.settings.snoozeMins = sm;
  }
  if (typeof (v = getPayloadValue(payload, 'PRIVACY_MODE')) !== 'undefined') {
    cfg.settings.privacyMode = !!v;
  }
  saveConfig(cfg);
  console.log('PillPulse: Synced watch settings to phone storage.');
}

var PAGE_CSS = "\n*{box-sizing:border-box;font-family:-apple-system,BlinkMacSystemFont,\"Segoe UI\",Roboto,sans-serif}\nbody{margin:0;padding:12px 12px 92px;transition:background .15s,color .15s}\nh1{margin:4px 0 2px;font-size:22px}\n.sub{margin:0 0 14px;font-size:13px}\n.card{border-radius:12px;padding:14px;margin-bottom:12px}\n.card h2{margin:0 0 10px;font-size:16px;display:flex;justify-content:space-between;align-items:center;gap:8px}\n.row{display:flex;justify-content:space-between;align-items:center;gap:10px;padding:10px 0}\n.row.dimmed{opacity:.45}\nlabel{font-size:14px;font-weight:500}\n.hint{font-size:12px;margin-top:2px}\nselect,input[type=text],input[type=number],input[type=time]{min-height:42px;padding:8px 10px;border-radius:8px;font-size:14px;border:1px solid;max-width:100%}\ninput[type=checkbox]{flex:none;width:22px;height:22px;margin:0}\n.btn{min-height:42px;border:none;border-radius:8px;padding:9px 14px;font-size:14px;font-weight:600;cursor:pointer;white-space:nowrap}\n.btn:disabled{opacity:.45;cursor:not-allowed}\n.small{min-height:40px;padding:7px 12px}\n.seg{min-height:42px;border:1px solid;border-radius:8px;padding:8px 14px;font-size:14px;font-weight:600;cursor:pointer;background:transparent}\n.segwrap{display:flex;gap:6px}\n.med-item{border:1px solid;border-radius:10px;padding:10px;margin-bottom:10px}\n.med-head{display:flex;justify-content:space-between;align-items:center;gap:8px;margin-bottom:8px}\n.grow{flex:1;min-width:0}\n.enabled{display:flex;align-items:center;gap:5px;font-size:12px;white-space:nowrap}\n.grid2{display:grid;grid-template-columns:1fr 1fr;gap:8px;margin-top:8px}\n.full{width:100%}\n.mt{margin-top:8px}\n.hrs{width:88px}\n.times-wrap{display:flex;flex-wrap:wrap;gap:6px;margin-top:6px;align-items:center}\n.verfoot{text-align:center;font-size:12px;margin:4px 0 8px}\n.save-bar{position:fixed;left:0;right:0;bottom:0;padding:10px 14px;display:flex;gap:10px}\n.save-bar .btn{flex:1;min-height:46px;padding:12px;font-size:15px}\n.dot{display:inline-block;width:14px;height:14px;border-radius:50%;border:1px solid rgba(128,128,128,.6);flex:none}\nbody.light{background:#f2f4f7;color:#1b2430}\nbody.light h1,body.light .card h2{color:#0f3d7a}\nbody.light .sub,body.light .hint,body.light .verfoot{color:#5a6675}\nbody.light .card{background:#fff;box-shadow:0 1px 3px rgba(0,0,0,.08)}\nbody.light .row{border-bottom:1px solid #eef1f5}\nbody.light select,body.light input[type=text],body.light input[type=number],body.light input[type=time]{background:#fff;color:#1b2430;border-color:#cfd8e3}\nbody.light .btn-primary{background:#1260cc;color:#fff}\nbody.light .btn-sec{background:#e7eef8;color:#0f3d7a}\nbody.light .btn-danger{background:#fdeaea;color:#b42318}\nbody.light .med-item{border-color:#e2e8f0;background:#fafcff}\nbody.light .save-bar{background:#fff;border-top:1px solid #dce3ec}\nbody.light .seg{border-color:#cfd8e3;color:#0f3d7a}\nbody.light .seg.on{background:#1260cc;color:#fff;border-color:#1260cc}\nbody.dark{background:#0e1116;color:#e8edf3}\nbody.dark h1,body.dark .card h2{color:#8ab4f8}\nbody.dark .sub,body.dark .hint,body.dark .verfoot{color:#9aa6b5}\nbody.dark .card{background:#181d25;box-shadow:0 1px 3px rgba(0,0,0,.5)}\nbody.dark .row{border-bottom:1px solid #262d38}\nbody.dark select,body.dark input[type=text],body.dark input[type=number],body.dark input[type=time]{background:#0f131a;color:#e8edf3;border-color:#39424f}\nbody.dark .btn-primary{background:#3b82f6;color:#fff}\nbody.dark .btn-sec{background:#263244;color:#bcd3f7}\nbody.dark .btn-danger{background:#3a1f22;color:#ff8a80}\nbody.dark .med-item{border-color:#2c3440;background:#12161d}\nbody.dark .save-bar{background:#181d25;border-top:1px solid #2c3440}\nbody.dark .seg{border-color:#39424f;color:#bcd3f7}\nbody.dark .seg.on{background:#3b82f6;color:#fff;border-color:#3b82f6}\nbody.dark{color-scheme:dark}\n";
var PAGE_BODY = "<h1>PillPulse</h1>\n<p class=\"sub\" id=\"mappingSummary\">Top = Snooze &bull; Middle = Skip &bull; Bottom = Taken</p>\n<div class=\"card\"><h2>Appearance</h2>\n<div class=\"row\"><div><label>Theme</label><div class=\"hint\">Applies to this page and your watch</div></div>\n<div class=\"segwrap\"><button type=\"button\" class=\"seg\" id=\"themeDark\">Dark</button><button type=\"button\" class=\"seg\" id=\"themeLight\">Light</button></div></div>\n</div>\n<div class=\"card\"><h2>Alarm &amp; Alert Settings</h2>\n<div class=\"row\"><div><label for=\"alarmType\">Alarm Type</label><div class=\"hint\">Repeating buzzes ~14s until answered</div></div>\n<select id=\"alarmType\"><option value=\"0\">Repeating (10-15s)</option><option value=\"1\">Single Buzz</option></select></div>\n<div class=\"row\"><div><label for=\"autoSnooze\">Auto-Snooze if Missed</label><div class=\"hint\">Re-alert after snooze interval</div></div>\n<input type=\"checkbox\" id=\"autoSnooze\"></div>\n<div class=\"row\"><div><label for=\"snoozeMins\">Snooze Duration</label></div>\n<select id=\"snoozeMins\"><option value=\"5\">5 min</option><option value=\"10\">10 min</option><option value=\"15\">15 min</option><option value=\"20\">20 min</option><option value=\"30\">30 min</option><option value=\"60\">60 min</option></select></div>\n<div class=\"row\" id=\"maxAutoSnoozeRow\"><div><label for=\"maxAutoSnooze\">Auto-Snooze Cap</label><div class=\"hint\">Stops buzzing if watch is unattended</div></div>\n<select id=\"maxAutoSnooze\"><option value=\"3\">3 times</option><option value=\"6\">6 times</option><option value=\"8\">8 times</option><option value=\"10\">10 times</option></select></div>\n<div class=\"row\"><div><label for=\"privacyMode\">Privacy Mode</label><div class=\"hint\">Show \"Medication Due\" instead of names</div></div>\n<input type=\"checkbox\" id=\"privacyMode\"></div>\n</div>\n<div class=\"card\"><h2>Timeline</h2>\n<div class=\"row\"><div><label for=\"timelinePins\">Timeline Pins</label><div class=\"hint\" id=\"timelinePinsHint\">Show upcoming doses in your Pebble Timeline. When enabled, expect a notification on your phone asking permission for PillPulse to add pins to your timeline.</div></div>\n<input type=\"checkbox\" id=\"timelinePins\"></div>\n</div>\n<div class=\"card\"><h2>Alert Buttons</h2>\n<div class=\"hint\" style=\"margin-bottom:6px\">Choose what each button does on the alert and medication screens. Default is Top = Snooze, Middle = Skip, Bottom = Dismiss / Taken. Picking an action already used by another button swaps the two.</div>\n<div class=\"row\"><div><label for=\"btnUp\">Top button</label></div>\n<select id=\"btnUp\" data-btn=\"0\"><option value=\"0\">Snooze</option><option value=\"1\">Skip</option><option value=\"2\">Dismiss / Taken</option></select></div>\n<div class=\"row\"><div><label for=\"btnSelect\">Middle button</label></div>\n<select id=\"btnSelect\" data-btn=\"1\"><option value=\"0\">Snooze</option><option value=\"1\">Skip</option><option value=\"2\">Dismiss / Taken</option></select></div>\n<div class=\"row\"><div><label for=\"btnDown\">Bottom button</label></div>\n<select id=\"btnDown\" data-btn=\"2\"><option value=\"0\">Snooze</option><option value=\"1\">Skip</option><option value=\"2\">Dismiss / Taken</option></select></div>\n<div class=\"row\"><button type=\"button\" class=\"btn btn-sec\" id=\"btnReset\">Reset to default layout</button></div>\n</div>\n<div class=\"card\"><h2><span>Medications (<span id=\"medCount\">0</span>/16)</span><button class=\"btn btn-primary\" type=\"button\" id=\"addMed\">+ Add Med</button></h2>\n<div id=\"medsList\"></div></div>\n<div class=\"card\"><h2><span>People &amp; Pets</span> <button class=\"btn btn-sec\" type=\"button\" id=\"addTaker\">+ Add Person/Pet</button></h2>\n<div id=\"takersHint\" class=\"hint\" style=\"margin-bottom:8px\"></div>\n<div id=\"takersList\"></div></div>\n" +
    '<div class="verfoot">PillPulse v' + APP_VERSION + '</div>' +
    "<div class=\"save-bar\"><button class=\"btn btn-sec\" type=\"button\" id=\"cancelBtn\">Cancel</button>\n<button class=\"btn btn-primary\" type=\"button\" id=\"saveBtn\">Save to Watch</button></div>";
var PAGE_SCRIPT = "\nvar COLORS = ['Red','Orange','Yellow','Green','Teal','Blue','Purple','White'];\nvar COLOR_HEX = ['#e53935','#fb8c00','#fdd835','#43a047','#00acc1','#1e88e5','#8e24aa','#cfd8dc'];\nvar SHAPES = ['Round','Oval','Capsule','Drop','Shield'];\nvar state = window.PILLPULSE_CFG || {};\nstate.settings = state.settings || {};\nif (typeof state.settings.darkMode === 'undefined') state.settings.darkMode = true;\n(function () {\n  var a = [parseInt(state.settings.btnUp, 10), parseInt(state.settings.btnSelect, 10), parseInt(state.settings.btnDown, 10)];\n  var ok = a.every(function (v) { return v === 0 || v === 1 || v === 2; }) && a[0] !== a[1] && a[0] !== a[2] && a[1] !== a[2];\n  if (!ok) a = [0, 1, 2];\n  state.settings.btnUp = a[0]; state.settings.btnSelect = a[1]; state.settings.btnDown = a[2];\n})();\nif (!state.takers || !state.takers.length) state.takers = [{id:0, name:'Me'}];\nif (!state.meds) state.meds = [];\nvar dirty = false;\n\nfunction $(id) { return document.getElementById(id); }\nfunction markDirty() { dirty = true; }\nfunction esc(s) { return String(s == null ? '' : s).replace(/&/g, '&amp;').replace(/\"/g, '&quot;').replace(/</g, '&lt;').replace(/>/g, '&gt;'); }\nfunction intOr(v, d) { var n = parseInt(v, 10); return isNaN(n) ? d : n; }\n\nfunction getReturnTo() {\n  var href = String(location.href || '');\n  var m = /[?&#]return_to=([^&#]+)/.exec(href);\n  if (m) { try { return decodeURIComponent(m[1]); } catch (e) { return m[1]; } }\n  return 'pebblejs://close#';\n}\n\nfunction minsToHHMM(m) { m = intOr(m, 480); var h = Math.floor(m / 60), mi = m % 60; return (h < 10 ? '0' : '') + h + ':' + (mi < 10 ? '0' : '') + mi; }\nfunction hhmmToMins(s) { var p = String(s || '08:00').split(':'); return intOr(p[0], 0) * 60 + intOr(p[1], 0); }\nfunction nextMedId() { var mx = 0; for (var i = 0; i < state.meds.length; i++) if ((state.meds[i].id || 0) > mx) mx = state.meds[i].id; return mx + 1; }\n\nfunction applyTheme(dark) {\n  document.body.className = dark ? 'dark' : 'light';\n  $('themeDark').className = 'seg' + (dark ? ' on' : '');\n  $('themeLight').className = 'seg' + (dark ? '' : ' on');\n}\nfunction setTheme(dark) {\n  state.settings.darkMode = !!dark;\n  applyTheme(!!dark);\n  markDirty();\n}\n\nfunction syncAutoSnoozeDim() {\n  var on = $('autoSnooze').checked;\n  var row = $('maxAutoSnoozeRow');\n  if (row) row.className = 'row' + (on ? '' : ' dimmed');\n  $('maxAutoSnooze').disabled = !on;\n}\n\nfunction readSettingsFromForm() {\n  var s = state.settings;\n  s.alarmType = intOr($('alarmType').value, 0) ? 1 : 0;\n  s.autoSnooze = $('autoSnooze').checked;\n  s.snoozeMins = intOr($('snoozeMins').value, 15);\n  s.maxAutoSnooze = intOr($('maxAutoSnooze').value, 6);\n  s.privacyMode = $('privacyMode').checked;\n  s.timelinePins = $('timelinePins').checked;\n}\n\nvar BTN_IDS = ['btnUp', 'btnSelect', 'btnDown'];\nvar ACTION_NAMES = ['Snooze', 'Skip', 'Dismiss / Taken'];\nfunction getButtons() { return [state.settings.btnUp, state.settings.btnSelect, state.settings.btnDown]; }\nfunction setButtons(a) { state.settings.btnUp = a[0]; state.settings.btnSelect = a[1]; state.settings.btnDown = a[2]; }\nfunction renderButtons() {\n  var a = getButtons();\n  for (var i = 0; i < 3; i++) $(BTN_IDS[i]).value = String(a[i]);\n  $('mappingSummary').innerHTML = 'Top = ' + ACTION_NAMES[a[0]] + ' &bull; Middle = ' + ACTION_NAMES[a[1]] + ' &bull; Bottom = ' + ACTION_NAMES[a[2]];\n}\n/* Auto-swap: if the chosen action is already on another button, that button gets this button's previous action. */\nfunction changeButton(slot, value) {\n  var a = getButtons();\n  var v = parseInt(value, 10);\n  if (!(v === 0 || v === 1 || v === 2)) { renderButtons(); return; }\n  var prev = a[slot];\n  if (v !== prev) {\n    for (var j = 0; j < 3; j++) { if (j !== slot && a[j] === v) { a[j] = prev; } }\n    a[slot] = v;\n    setButtons(a);\n    markDirty();\n  }\n  renderButtons();\n}\nfunction resetButtons() { setButtons([0, 1, 2]); markDirty(); renderButtons(); }\n\nfunction renderSettings() {\n  var s = state.settings;\n  $('alarmType').value = String(s.alarmType ? 1 : 0);\n  $('autoSnooze').checked = !!s.autoSnooze;\n  $('snoozeMins').value = String(s.snoozeMins || 15);\n  $('maxAutoSnooze').value = String(s.maxAutoSnooze || 6);\n  $('privacyMode').checked = !!s.privacyMode;\n  $('timelinePins').checked = s.timelinePins === true;\n  applyTheme(s.darkMode !== false);\n  syncAutoSnoozeDim();\n  renderButtons();\n}\n\nfunction renderTakers() {\n  var multi = state.takers.length > 1;\n  $('addTaker').disabled = (state.takers.length >= 6);\n  $('takersHint').textContent = multi\n    ? 'Multi-user mode active: person/pet names will show on watch alerts & list.'\n    : 'Single-user mode active: no person labels shown on your watch.';\n  var html = '';\n  for (var i = 0; i < state.takers.length; i++) {\n    html += '<div class=\"row\"><input type=\"text\" maxlength=\"15\" data-taker=\"' + i + '\" value=\"' + esc(state.takers[i].name) + '\">';\n    if (state.takers.length > 1) html += '<button type=\"button\" class=\"btn btn-danger\" data-action=\"removeTaker\" data-i=\"' + i + '\">Remove</button>';\n    html += '</div>';\n  }\n  if (state.takers.length >= 6) html += '<div class=\"hint\">Maximum of 6 people/pets.</div>';\n  $('takersList').innerHTML = html;\n}\n\nfunction renderMeds() {\n  $('medCount').textContent = String(state.meds.length);\n  $('addMed').disabled = (state.meds.length >= 16);\n  var el = $('medsList');\n  if (!state.meds.length) { el.innerHTML = '<div class=\"hint\">No medications yet. Tap + Add Med to create one.</div>'; return; }\n  var multi = state.takers.length > 1;\n  var html = '';\n  for (var i = 0; i < state.meds.length; i++) {\n    var m = state.meds[i];\n    var hex = COLOR_HEX[m.color || 0] || '#1e88e5';\n    html += '<div class=\"med-item\" data-med=\"' + i + '\">';\n    html += '<div class=\"med-head\"><span class=\"dot\" style=\"background:' + hex + '\"></span>';\n    html += '<input class=\"grow\" type=\"text\" maxlength=\"23\" placeholder=\"Medication name\" data-med-field=\"name\" data-i=\"' + i + '\" value=\"' + esc(m.name) + '\">';\n    html += '<label class=\"enabled\"><input type=\"checkbox\" data-med-field=\"active\" data-i=\"' + i + '\"' + (m.active === false ? '' : ' checked') + '> On</label>';\n    html += '<button type=\"button\" class=\"btn btn-danger\" data-action=\"removeMed\" data-i=\"' + i + '\">Delete</button></div>';\n    html += '<div class=\"grid2\">';\n    html += '<div><label class=\"hint\">Shape</label><br><select class=\"full\" data-med-field=\"shape\" data-i=\"' + i + '\">';\n    for (var s = 0; s < SHAPES.length; s++) html += '<option value=\"' + s + '\"' + ((m.shape || 0) == s ? ' selected' : '') + '>' + SHAPES[s] + '</option>';\n    html += '</select></div>';\n    html += '<div><label class=\"hint\">Color</label><br><select class=\"full\" data-med-field=\"color\" data-i=\"' + i + '\">';\n    for (var c = 0; c < COLORS.length; c++) html += '<option value=\"' + c + '\"' + ((m.color || 0) == c ? ' selected' : '') + '>' + COLORS[c] + '</option>';\n    html += '</select></div></div>';\n    if (multi) {\n      html += '<div class=\"mt\"><label class=\"hint\">For Person / Pet</label><br><select class=\"full\" data-med-field=\"takerId\" data-i=\"' + i + '\">';\n      for (var k = 0; k < state.takers.length; k++) html += '<option value=\"' + k + '\"' + ((m.takerId || 0) == k ? ' selected' : '') + '>' + esc(state.takers[k].name) + '</option>';\n      html += '</select></div>';\n    }\n    html += '<div class=\"mt\"><label class=\"hint\">Schedule</label><br><select class=\"full\" data-med-field=\"scheduleType\" data-i=\"' + i + '\">';\n    html += '<option value=\"0\"' + ((m.scheduleType || 0) == 0 ? ' selected' : '') + '>Fixed Daily Times</option>';\n    html += '<option value=\"1\"' + ((m.scheduleType || 0) == 1 ? ' selected' : '') + '>Interval (Every X Hours)</option>';\n    html += '</select></div>';\n    if ((m.scheduleType || 0) == 0) {\n      var times = (m.dailyMinutes && m.dailyMinutes.length) ? m.dailyMinutes : [480];\n      m.dailyMinutes = times;\n      html += '<div class=\"times-wrap\">';\n      for (var t = 0; t < times.length; t++) {\n        html += '<input type=\"time\" data-med-field=\"time\" data-i=\"' + i + '\" data-t=\"' + t + '\" value=\"' + minsToHHMM(times[t]) + '\">';\n        if (times.length > 1) html += '<button type=\"button\" class=\"btn btn-danger small\" data-action=\"removeTime\" data-i=\"' + i + '\" data-t=\"' + t + '\">x</button>';\n      }\n      if (times.length < 4) html += '<button type=\"button\" class=\"btn btn-sec small\" data-action=\"addTime\" data-i=\"' + i + '\">+ Time</button>';\n      html += '</div>';\n    } else {\n      var hrs = (m.intervalMinutes || 480) / 60;\n      hrs = Math.round(hrs * 4) / 4;\n      html += '<div class=\"times-wrap\"><span class=\"hint\">Every</span><input type=\"number\" min=\"0.5\" max=\"168\" step=\"0.5\" class=\"hrs\" data-med-field=\"intervalHours\" data-i=\"' + i + '\" value=\"' + hrs + '\"><span class=\"hint\">hours (resets when marked Taken)</span></div>';\n    }\n    html += '</div>';\n  }\n  if (state.meds.length >= 16) html += '<div class=\"hint\">Maximum of 16 medications.</div>';\n  el.innerHTML = html;\n}\n\nfunction addMed() {\n  if (state.meds.length >= 16) { renderMeds(); return; }\n  state.meds.push({id: nextMedId(), active: true, name: '', takerId: 0, shape: 2, color: 5, scheduleType: 0, dailyMinutes: [480], intervalMinutes: 480});\n  markDirty();\n  renderMeds();\n  var items = document.querySelectorAll('.med-item');\n  var last = items[items.length - 1];\n  if (last) {\n    var input = last.querySelector('input[data-med-field=name]');\n    if (last.scrollIntoView) { try { last.scrollIntoView({behavior: 'smooth', block: 'center'}); } catch (e) { last.scrollIntoView(false); } }\n    if (input) { try { input.focus(); } catch (e2) {} }\n  }\n}\nfunction addTaker() {\n  if (state.takers.length >= 6) return;\n  state.takers.push({id: state.takers.length, name: 'Person ' + (state.takers.length + 1)});\n  markDirty();\n  renderTakers();\n  renderMeds();\n}\n\nfunction onClick(ev) {\n  var el = ev.target;\n  while (el && el !== document && !(el.getAttribute && (el.getAttribute('data-action') || el.id))) el = el.parentNode;\n  if (!el || el === document) return;\n  var action = el.getAttribute('data-action');\n  var i = intOr(el.getAttribute('data-i'), -1);\n  var t = intOr(el.getAttribute('data-t'), -1);\n  if (el.id === 'addMed') { addMed(); return; }\n  if (el.id === 'addTaker') { addTaker(); return; }\n  if (el.id === 'themeDark') { setTheme(true); return; }\n  if (el.id === 'themeLight') { setTheme(false); return; }\n  if (el.id === 'btnReset') { resetButtons(); return; }\n  if (el.id === 'cancelBtn') { cancelConfig(); return; }\n  if (el.id === 'saveBtn') { saveAndClose(); return; }\n  if (action === 'removeMed' && i >= 0) { state.meds.splice(i, 1); markDirty(); renderMeds(); }\n  else if (action === 'removeTaker' && i >= 0 && state.takers.length > 1) {\n    state.takers.splice(i, 1);\n    for (var a = 0; a < state.takers.length; a++) state.takers[a].id = a;\n    for (var b = 0; b < state.meds.length; b++) {\n      var tid = state.meds[b].takerId || 0;\n      if (tid === i) state.meds[b].takerId = 0; else if (tid > i) state.meds[b].takerId = tid - 1;\n    }\n    markDirty(); renderTakers(); renderMeds();\n  }\n  else if (action === 'addTime' && i >= 0) {\n    var m = state.meds[i];\n    if (!m.dailyMinutes) m.dailyMinutes = [480];\n    if (m.dailyMinutes.length < 4) { m.dailyMinutes.push(1200); markDirty(); renderMeds(); }\n  }\n  else if (action === 'removeTime' && i >= 0 && t >= 0) {\n    var mm = state.meds[i];\n    if (mm.dailyMinutes && mm.dailyMinutes.length > 1) { mm.dailyMinutes.splice(t, 1); markDirty(); renderMeds(); }\n  }\n}\n\nfunction onChange(ev) {\n  var el = ev.target;\n  if (!el || !el.getAttribute) return;\n  if (el.getAttribute('data-taker') != null) {\n    var ti = intOr(el.getAttribute('data-taker'), -1);\n    if (ti >= 0) { state.takers[ti].name = el.value; markDirty(); renderMeds(); }\n    return;\n  }\n  var field = el.getAttribute('data-med-field');\n  if (!field) {\n    var bslot = el.getAttribute('data-btn');\n    if (bslot != null) { changeButton(intOr(bslot, 0), el.value); return; }\n    if (el.id === 'autoSnooze') { syncAutoSnoozeDim(); markDirty(); return; }\n    if (el.id === 'alarmType' || el.id === 'snoozeMins' || el.id === 'maxAutoSnooze' || el.id === 'privacyMode' || el.id === 'timelinePins') markDirty();\n    return;\n  }\n  var i = intOr(el.getAttribute('data-i'), -1);\n  if (i < 0 || i >= state.meds.length) return;\n  var m = state.meds[i];\n  markDirty();\n  if (field === 'name') { m.name = el.value; }\n  else if (field === 'active') { m.active = !!el.checked; }\n  else if (field === 'shape') { m.shape = intOr(el.value, 0); }\n  else if (field === 'color') {\n    m.color = intOr(el.value, 0);\n    var item = el; while (item && !(item.getAttribute && item.getAttribute('data-med') != null)) item = item.parentNode;\n    var dot = item && item.querySelector('.dot');\n    if (dot) dot.style.background = COLOR_HEX[m.color] || '#1e88e5';\n  }\n  else if (field === 'takerId') { m.takerId = intOr(el.value, 0); }\n  else if (field === 'scheduleType') { m.scheduleType = intOr(el.value, 0) ? 1 : 0; renderMeds(); }\n  else if (field === 'time') {\n    var t = intOr(el.getAttribute('data-t'), -1);\n    if (t >= 0 && m.dailyMinutes) m.dailyMinutes[t] = hhmmToMins(el.value);\n  }\n  else if (field === 'intervalHours') {\n    var h = parseFloat(el.value);\n    if (isNaN(h)) h = 8;\n    if (h < 0.5) h = 0.5;\n    if (h > 168) h = 168;\n    h = Math.round(h * 4) / 4;\n    el.value = String(h);\n    m.intervalMinutes = Math.round(h * 60);\n  }\n}\n\nfunction cancelConfig() { location.href = getReturnTo(); }\n\nfunction saveAndClose() {\n  readSettingsFromForm();\n  for (var i = 0; i < state.meds.length; i++) {\n    var m = state.meds[i];\n    m.name = String(m.name || '').replace(/^\\s+|\\s+$/g, '') || ('Medication ' + (i + 1));\n    if (m.dailyMinutes && m.dailyMinutes.length) m.dailyMinutes.sort(function (a, b) { return a - b; });\n  }\n  for (var j = 0; j < state.takers.length; j++) {\n    state.takers[j].name = String(state.takers[j].name || '').replace(/\\|/g, ' ').replace(/^\\s+|\\s+$/g, '') || ('Person ' + (j + 1));\n  }\n  var ret = getReturnTo();\n  var sep = ret.indexOf('#') >= 0 ? '' : '#';\n  location.href = ret + sep + encodeURIComponent(JSON.stringify(state));\n}\n\nfunction init() {\n  document.addEventListener('click', onClick, false);\n  document.addEventListener('change', onChange, false);\n  document.addEventListener('input', function (ev) {\n    var el = ev.target;\n    if (!el || !el.getAttribute) return;\n    if (el.getAttribute('data-med-field') === 'name') {\n      var i = intOr(el.getAttribute('data-i'), -1);\n      if (i >= 0 && state.meds[i]) { state.meds[i].name = el.value; markDirty(); }\n    } else if (el.getAttribute('data-taker') != null) {\n      var ti = intOr(el.getAttribute('data-taker'), -1);\n      if (ti >= 0 && state.takers[ti]) { state.takers[ti].name = el.value; markDirty(); }\n    }\n  }, false);\n  renderSettings();\n  renderTakers();\n  renderMeds();\n}\nif (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', init, false); else init();\n";

function buildConfigHtml(cfg) {
  // Config is passed into the page as a JS object literal. Escape characters that
  // could break out of the <script> block or terminate JS strings (U+2028/2029).
  var cfgJson = JSON.stringify(cfg)
    .replace(/</g, '\\u003c')
    .replace(/>/g, '\\u003e')
    .replace(/&/g, '\\u0026')
    .replace(/\u2028/g, '\\u2028')
    .replace(/\u2029/g, '\\u2029');
  return '<!DOCTYPE html><html><head><meta charset="utf-8">' +
    '<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1">' +
    '<title>PillPulse Settings</title><style>' + PAGE_CSS + '</style></head>' +
    '<body class="' + (cfg.settings.darkMode === false ? 'light' : 'dark') + '">' + PAGE_BODY +
    '<script>window.PILLPULSE_CFG=' + cfgJson + ';' + PAGE_SCRIPT + '</' + 'script></body></html>';
}

function buildConfigUrl(cfg) {
  // encodeURIComponent escapes '#', '%', quotes, etc. so the data: URI is never truncated.
  return 'data:text/html;charset=utf-8,' + encodeURIComponent(buildConfigHtml(cfg));
}

Pebble.addEventListener('ready', function() {
  console.log('PillPulse PKJS ready');
  try {
    var req = {};
    req[keys.MSG_TYPE] = 5;
    Pebble.sendAppMessage(req, function() {}, function() {});
  } catch (e) {}
});

Pebble.addEventListener('appmessage', function(e) {
  if (e && e.payload) {
    applyWatchSettingsPayload(e.payload);
  }
});

Pebble.addEventListener('showConfiguration', function() {
  Pebble.openURL(buildConfigUrl(loadConfig()));
});

Pebble.addEventListener('webviewclosed', function(e) {
  if (!e || !e.response || e.response === 'CANCELLED') return;
  try {
    var raw = e.response;
    try { raw = decodeURIComponent(raw); } catch (e2) { /* already decoded */ }
    var cfg = normalizeConfig(JSON.parse(raw));
    saveConfig(cfg);
    syncConfigToWatch(cfg);
    pushTimelinePins(cfg);
  } catch (err) {
    console.log('PillPulse: Failed to parse config response: ' + err);
  }
});
