/*
 * Pebble Roon Face - PebbleKit JS Companion
 * Copyright (c) 2026 J_B
 *
 * Released under the MIT License.
 *
 * AI Disclosure: Portions of this file were generated and optimized with the assistance of generative AI.
 * Co-Authored-By: Google Gemini <noreply@google.com>
 */

var Clay = require('@rebble/clay');
var clayConfig = require('./config.js');

var customClayFile = null;
var devConfig = {};

var customClay = new Clay(clayConfig, customClayFile, { autoHandleEvents: false });

var DEFAULT_IP = devConfig.ip || "192.168.1.50";
var DEFAULT_PORT = "3000";

var g_isPlaying = false;
var g_messageQueue = [];
var g_isSendingMessage = false;
var g_pollTimer = null;
var g_lastCommandTimes = {};
var g_retryCount = 0;

var g_lastData = {};
var g_errorCount = 0;
var g_isWatchIdle = true;

// Volume Resync State
var g_volSyncTimer = null;
var g_forceVolSync = false;

function getBridgeUrl() {
  var rawHost = (localStorage.getItem('bridge_ip') || DEFAULT_IP).trim();
  var rawPort = localStorage.getItem('bridge_port');
  var port = (rawPort === null) ? DEFAULT_PORT : rawPort.trim();
  var rawHttps = localStorage.getItem('bridge_https');
  var useHttps = (rawHttps === 'true' || rawHttps === '1' || rawHttps === true);

  if (/^https:\/\//i.test(rawHost)) {
    useHttps = true;
    rawHost = rawHost.replace(/^https:\/\//i, '');
  } else if (/^http:\/\//i.test(rawHost)) {
    rawHost = rawHost.replace(/^http:\/\//i, '');
  }

  rawHost = rawHost.replace(/\/+$/, '');

  var slashIdx = rawHost.indexOf('/');
  var authority = (slashIdx === -1) ? rawHost : rawHost.substring(0, slashIdx);
  var basePath = (slashIdx === -1) ? '' : rawHost.substring(slashIdx);

  var isStandardPort = (useHttps && port === '443') || (!useHttps && port === '80');
  if (port && !isStandardPort && !/:\d+$/.test(authority)) {
    authority = authority + ':' + port;
  }

  return (useHttps ? 'https://' : 'http://') + authority + basePath + '/';
}

function sendAppMessageQueue(dictionary) {
  if (g_messageQueue.length > 1) {
    // Merge overlapping keys into the pending payload to ensure the newest
    // state is transmitted without growing the queue
    for (var key in dictionary) {
      if (dictionary.hasOwnProperty(key)) {
        g_messageQueue[1][key] = dictionary[key];
      }
    }
  } else {
    g_messageQueue.push(dictionary);
  }
  pumpQueue();
}

function pumpQueue() {
  if (g_isSendingMessage || g_messageQueue.length === 0) return;
  g_isSendingMessage = true;
  var dict = g_messageQueue[0];

  Pebble.sendAppMessage(dict,
    function(e) {
      g_messageQueue.shift();
      g_isSendingMessage = false;
      g_retryCount = 0;
      pumpQueue();
    },
    function(e) {
      g_isSendingMessage = false;
      g_retryCount++;
      if (g_retryCount >= 3) {
        g_messageQueue.shift();
        g_retryCount = 0;
        // Safety net: wipe the diff cache so the next poll triggers a full UI repaint
        g_lastData = {};
      }
      setTimeout(pumpQueue, 100);
    }
  );
}

function sendBridgeCommand(command) {
  var req = new XMLHttpRequest();
  var url = getBridgeUrl() + command;
  console.log("[Roon Face] TX Command: " + url);

  req.open('GET', url, true);
  req.setRequestHeader("Cache-Control", "no-cache, no-store, must-revalidate");

  req.onload = function() {
    if (req.status === 200) {
      sendToWatch(req.responseText);
      if (command !== 'status' && command !== 'launch') {
        setTimeout(fetchStatus, 350);
      }
    } else {
      console.log("[Roon Face] HTTP Error " + req.status + " on " + command);
    }
  };
  req.send(null);
}

function scheduleNextFetch() {
  if (g_pollTimer) clearTimeout(g_pollTimer);

  var pollInterval = 30000;

  if (g_errorCount > 0) {
    // Silence background polling while resting in error state to conserve battery
    if (g_isWatchIdle) {
      return;
    }
    pollInterval = Math.min(60000, 3000 * Math.pow(2, g_errorCount));
  } else if (g_isPlaying) {
    pollInterval = g_isWatchIdle ? 10000 : 3000;
  }

  g_pollTimer = setTimeout(fetchStatus, pollInterval);
}

function fetchStatus(isLaunch) {
  if (g_pollTimer) {
    clearTimeout(g_pollTimer);
    g_pollTimer = null;
  }
  var endpoint = (isLaunch === true) ? 'launch' : 'status';
  var req = new XMLHttpRequest();
  var url = getBridgeUrl() + endpoint;

  req.open('GET', url, true);
  req.setRequestHeader("Cache-Control", "no-cache, no-store, must-revalidate");

  req.onload = function() {
    if (req.status === 200) {
      sendToWatch(req.responseText);
    } else {
      console.log("[Roon Face] HTTP Error " + req.status + " on " + endpoint);
      sendErrorToWatch();
    }
    scheduleNextFetch();
  };
  req.onerror = function() {
    console.log("[Roon Face] Network connection failed on " + endpoint);
    sendErrorToWatch();
    scheduleNextFetch();
  };
  req.ontimeout = function() {
    console.log("[Roon Face] Request timed out on " + endpoint);
    sendErrorToWatch();
    scheduleNextFetch();
  };
  req.timeout = 4000;
  req.send(null);
}

function getBasePayload() {
  var rawFont = localStorage.getItem('font_size');
  var savedFont = (rawFont === 'large' || rawFont === '2') ? 2 : (rawFont === 'small' || rawFont === '0') ? 0 : 1;

  var rawScroll = localStorage.getItem('scroll_text');
  var scrollMode = (rawScroll === 'true') ? 1 : (parseInt(rawScroll, 10) || 0);

  var rawTouch = localStorage.getItem('enable_touch');
  var isTouchEnabled = (rawTouch === 'false' || rawTouch === '0' || rawTouch === false || rawTouch === "") ? 0 : 1;

  var rawQuiet = localStorage.getItem('respect_quiet_time');
  var isQuietEnabled = (rawQuiet === 'false' || rawQuiet === '0' || rawQuiet === false || rawQuiet === "") ? 0 : 1;

  var rawFlickVibes = localStorage.getItem('enable_flick_vibes');
  var isFlickVibes = (rawFlickVibes === 'false' || rawFlickVibes === '0' || rawFlickVibes === false) ? 0 : 1;

  var flickWakeMode = parseInt(localStorage.getItem('flick_wake_mode'), 10) || 0;

  var rawTheme = localStorage.getItem('theme');
  var isLightMode = (rawTheme === 'true' || rawTheme === '1' || rawTheme === true) ? 1 : 0;

  return {
    'font_size': savedFont,
    'scroll_text': scrollMode,
    'enable_touch': isTouchEnabled,
    'respect_quiet_time': isQuietEnabled,
    'enable_flick_vibes': isFlickVibes,
    'flick_wake_mode': flickWakeMode,
    'theme': isLightMode
  };
}

function sendErrorToWatch() {
  g_errorCount++;
  g_lastData = {}; // Clear diff cache so the next successful ping sends all data
  sendAppMessageQueue({ 'error': 1 });
}

function sendConfigToWatch() {
  var payload = getBasePayload();
  payload['error'] = 0;
  sendAppMessageQueue(payload);
}

function sendToWatch(responseText) {
  try {
    var response = JSON.parse(responseText);
    g_errorCount = 0;

    if (response.is_playing !== undefined) g_isPlaying = response.is_playing;

    var safeVolume = -1;
    var volMax = 100;
    var isFixed = (response.is_fixed_volume === true);

    if (response.volume !== undefined && response.volume !== null) {
      if (typeof response.volume === 'object') {
        safeVolume = parseInt(response.volume.value, 10);
        if (response.volume.type === 'fixed') isFixed = true;

        if (response.volume.hard_limit_max !== undefined && response.volume.hard_limit_max !== null) {
          volMax = parseInt(response.volume.hard_limit_max, 10);
        } else if (response.volume.max !== undefined && response.volume.max !== null) {
          volMax = parseInt(response.volume.max, 10);
        }
      } else {
        safeVolume = parseInt(response.volume, 10);
      }
    } else if (response.volume_value !== undefined && response.volume_value !== null) {
      safeVolume = parseInt(response.volume_value, 10);
    } else if (response.level !== undefined && response.level !== null) {
      safeVolume = parseInt(response.level, 10);
    }

    if (isNaN(safeVolume)) safeVolume = -1;
    if (isNaN(volMax)) volMax = 100;

    var newData = {
      zone_name: response.zone || "Unknown",
      track: response.track || "",
      artist: response.artist || "",
      is_playing: response.is_playing ? 1 : 0,
      volume_val: safeVolume,
      volume_max: volMax,
      is_fixed: isFixed ? 1 : 0
    };

    var changed = false;
    var payload = {};

    for (var key in newData) {
      if (newData[key] !== g_lastData[key]) {
        changed = true;
        payload[key] = newData[key];
        g_lastData[key] = newData[key];
      }
    }

    if (g_forceVolSync) {
      payload['volume_val'] = newData.volume_val;
      payload['volume_max'] = newData.volume_max;
      payload['is_fixed'] = newData.is_fixed;

      g_lastData['volume_val'] = newData.volume_val;
      g_lastData['volume_max'] = newData.volume_max;
      g_lastData['is_fixed'] = newData.is_fixed;

      changed = true;
      g_forceVolSync = false;
    }

    if (changed) {
      payload['error'] = 0;
      sendAppMessageQueue(payload);
    }
  } catch (err) {
    console.log("[Roon Face] JSON Parse Error: " + err);
  }
}

Pebble.addEventListener('ready', function() {
  sendConfigToWatch();
  fetchStatus(true);
});

Pebble.addEventListener('appmessage', function(e) {
  var command = e.payload['command'] || e.payload['KEY_COMMAND'] || e.payload['0'] || e.payload[0];

  if (command === "idle_true") {
    g_isWatchIdle = true;
    scheduleNextFetch();
    return;
  }

  if (command === "idle_false") {
    g_isWatchIdle = false;
    g_errorCount = 0;
    g_lastData = {};
    fetchStatus(true);
    return;
  }

  if (command === "launch") {
    g_errorCount = 0;
    g_lastData = {};
    fetchStatus(true);
    return;
  }

  if (command === "retry_connection") {
    g_errorCount = 0;
    g_lastData = {};
    g_isWatchIdle = false;
    fetchStatus(true);
    return;
  }

  if (command === "status") {
    g_lastData = {};
    fetchStatus(false);
    return;
  }

  var now = Date.now();
  var lastTime = g_lastCommandTimes[command] || 0;
  if ((command === "next" || command === "previous" || command === "playpause" || command === "next_zone" || command === "prev_zone") && (now - lastTime < 500)) {
    console.log("[Roon Face] Dropping debounced command: " + command);
    return;
  }
  g_lastCommandTimes[command] = now;

  if (command === "playpause") {
    sendBridgeCommand(command);
  } else if ((command === "next" || command === "previous") && !g_isPlaying) {
    sendBridgeCommand(command);
    setTimeout(function() { sendBridgeCommand("pause"); }, 2500);
  } else if (command === "vol_up" || command === "vol_down") {
    sendBridgeCommand(command);

    if (g_volSyncTimer) clearTimeout(g_volSyncTimer);
    g_volSyncTimer = setTimeout(function() {
      g_forceVolSync = true;
      fetchStatus(false);
    }, 1700);
  } else if (command) {
    sendBridgeCommand(command);
  }
});

Pebble.addEventListener('showConfiguration', function(e) {
  Pebble.openURL(customClay.generateUrl());
});

Pebble.addEventListener('webviewclosed', function(e) {
  if (!e || !e.response || e.response === "CANCELLED") {
    return;
  }

  try {
    try { customClay.getSettings(e.response, false); } catch(ex) {}

    var responseDict = JSON.parse(decodeURIComponent(e.response));

    function extractVal(key) {
      if (responseDict[key] !== undefined) {
        var val = (typeof responseDict[key] === 'object' && responseDict[key] !== null && 'value' in responseDict[key])
          ? responseDict[key].value
          : responseDict[key];
        return (val === null || val === undefined) ? "" : val.toString();
      }
      return null;
    }

    var ip = extractVal('bridge_ip') !== null ? extractVal('bridge_ip') : extractVal('ip');
    var port = extractVal('bridge_port') !== null ? extractVal('bridge_port') : extractVal('port');
    var httpsFlag = extractVal('bridge_https') !== null ? extractVal('bridge_https') : extractVal('https');

    if (ip !== null) localStorage.setItem('bridge_ip', ip);
    if (port !== null) localStorage.setItem('bridge_port', port);
    if (httpsFlag !== null) localStorage.setItem('bridge_https', httpsFlag);

    var keys = ['font_size', 'scroll_text', 'enable_touch', 'respect_quiet_time', 'enable_flick_vibes', 'flick_wake_mode', 'theme'];
    keys.forEach(function(k) {
      var val = extractVal(k);
      if (val !== null) localStorage.setItem(k, val);
    });

    g_errorCount = 0;
    g_lastData = {};
    sendConfigToWatch();
    fetchStatus(true);

  } catch(err) {
    console.log("[Roon Face] Error parsing settings: " + err);
  }
});
