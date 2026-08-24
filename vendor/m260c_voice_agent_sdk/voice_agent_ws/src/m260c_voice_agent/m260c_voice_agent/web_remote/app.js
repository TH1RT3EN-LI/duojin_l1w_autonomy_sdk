(function () {
  "use strict";

  const STATUS_POLL_INTERVAL_MS = 1500;
  const STORAGE_KEY = "m260c_voice_remote_host";

  const state = {
    backendDryRun: false,
    lastRequestId: "",
    guideScenes: [],
    statusPollInFlight: false,
    suppressSwitchEvent: false,
    pendingForceAction: null,
  };

  const hostInput = document.getElementById("hostInput");
  const connectButton = document.getElementById("connectButton");
  const reloadButton = document.getElementById("reloadButton");
  const statusText = document.getElementById("statusText");
  const dialogueSwitch = document.getElementById("dialogueSwitch");
  const stopGuideButton = document.getElementById("stopGuideButton");
  const sceneHeader = document.getElementById("sceneHeader");
  const sceneList = document.getElementById("sceneList");
  const forceDialog = document.getElementById("forceDialog");
  const forceTitle = document.getElementById("forceTitle");
  const forceMessage = document.getElementById("forceMessage");
  const cancelForceButton = document.getElementById("cancelForceButton");
  const confirmForceButton = document.getElementById("confirmForceButton");

  function init() {
    const savedHost = localStorage.getItem(STORAGE_KEY) || defaultBaseUrl();
    hostInput.value = savedHost;
    hostInput.addEventListener("input", () => {
      localStorage.setItem(STORAGE_KEY, hostInput.value.trim());
    });
    hostInput.addEventListener("keydown", (event) => {
      if (event.key === "Enter") {
        refreshAll(true);
      }
    });
    connectButton.addEventListener("click", () => refreshAll(true));
    reloadButton.addEventListener("click", () => refreshAll(true));
    stopGuideButton.addEventListener("click", stopGuide);
    dialogueSwitch.addEventListener("change", onDialogueSwitchChanged);
    confirmForceButton.addEventListener("click", () => {
      const action = state.pendingForceAction;
      state.pendingForceAction = null;
      if (action) {
        action();
      }
    });
    cancelForceButton.addEventListener("click", () => {
      state.pendingForceAction = null;
      pollStatus();
    });

    if (savedHost.trim()) {
      refreshAll(false);
    } else {
      setStatus("warn", "状态：未连接", "请输入 WSL/工控机 IP。");
      renderScenes();
    }
    window.setInterval(pollStatus, STATUS_POLL_INTERVAL_MS);
  }

  function defaultBaseUrl() {
    if (window.location && window.location.origin && window.location.protocol.indexOf("http") === 0) {
      return window.location.origin;
    }
    return "";
  }

  function normalizeBaseUrl(rawInput) {
    const value = String(rawInput || "").trim();
    if (!value) {
      return null;
    }
    if (/^[a-z][a-z0-9+.-]*:\/\//i.test(value)) {
      try {
        const parsed = new URL(value);
        if (parsed.protocol !== "http:" && parsed.protocol !== "https:") {
          return null;
        }
        parsed.pathname = parsed.pathname.replace(/\/+$/, "");
        parsed.search = "";
        parsed.hash = "";
        return parsed.toString().replace(/\/$/, "");
      } catch (error) {
        return null;
      }
    }
    if (/^[a-z][a-z0-9+.-]*:/i.test(value)) {
      return null;
    }
    const host = value.replace(/\/+$/, "");
    const hasBracketedIpv6 = host.startsWith("[") && host.indexOf("]") > 0;
    const hasPort = hasBracketedIpv6 ? host.slice(host.indexOf("]") + 1).startsWith(":") : /^[^:]+:\d+$/.test(host);
    return "http://" + host + (hasPort ? "" : ":7447");
  }

  function currentBaseUrl() {
    return normalizeBaseUrl(hostInput.value);
  }

  async function refreshAll(userInitiated) {
    const baseUrl = currentBaseUrl();
    if (!baseUrl) {
      setStatus("warn", "状态：未连接", "请输入有效 IP，例如 192.168.1.20。");
      return;
    }
    localStorage.setItem(STORAGE_KEY, hostInput.value.trim());
    setStatus("warn", "状态：连接中", baseUrl);

    const health = await requestJson(baseUrl, "GET", "/health");
    if (!isHttpSuccess(health)) {
      updateLastRequest(health);
      setStatus("error", "状态：连接失败", describeError(health));
      return;
    }
    state.backendDryRun = Boolean(health.body.dry_run);
    updateLastRequest(health);

    const scenes = await requestJson(baseUrl, "GET", "/guide/scenes");
    if (isHttpSuccess(scenes)) {
      state.guideScenes = parseGuideScenes(scenes.body);
      updateLastRequest(scenes);
      renderScenes();
    } else {
      updateLastRequest(scenes);
      setStatus("error", "状态：景点读取失败", describeError(scenes));
      return;
    }

    const status = await requestJson(baseUrl, "GET", "/voice/status");
    if (isHttpSuccess(status)) {
      updateLastRequest(status);
      handleStatus(status.body, false);
    } else if (userInitiated) {
      updateLastRequest(status);
      setStatus("error", "状态：读取失败", describeError(status));
    }
  }

  async function pollStatus() {
    const baseUrl = currentBaseUrl();
    if (!baseUrl || state.statusPollInFlight) {
      return;
    }
    state.statusPollInFlight = true;
    const result = await requestJson(baseUrl, "GET", "/voice/status");
    state.statusPollInFlight = false;
    updateLastRequest(result);
    if (isHttpSuccess(result)) {
      handleStatus(result.body, true);
    } else {
      setStatus("error", "状态：连接中断", describeError(result));
    }
  }

  async function playGuide(scene, force) {
    const baseUrl = currentBaseUrl();
    if (!baseUrl) {
      setStatus("warn", "状态：未连接", "请输入 WSL/工控机 IP。");
      return;
    }
    const payload = { scene_id: scene.id };
    if (force) {
      payload.force = true;
    }
    setStatus("warn", "状态：发送导览指令", scene.title);
    const result = await requestJson(baseUrl, "POST", "/guide/play", payload);
    updateLastRequest(result);
    if (isHttpSuccess(result)) {
      setStatus("ok", "状态：导览播放中", scene.title + requestLineSuffix());
      handleStatus(result.body, false);
      pollStatus();
      return;
    }
    if (result.status === 409 && errorCode(result) === "dialogue_running") {
      setSwitchChecked(true);
      showForceDialog("对话模式正在运行", "停止对话并播放“" + scene.title + "”？", () => playGuide(scene, true));
      setStatus("warn", "状态：对话模式正在运行", describeError(result));
      return;
    }
    setStatus("error", "状态：导览启动失败", describeError(result));
    pollStatus();
  }

  async function stopGuide() {
    const baseUrl = currentBaseUrl();
    if (!baseUrl) {
      setStatus("warn", "状态：未连接", "请输入 WSL/工控机 IP。");
      return;
    }
    setStatus("warn", "状态：停止导览中", serviceDetailLine());
    const result = await requestJson(baseUrl, "POST", "/guide/stop", {});
    updateLastRequest(result);
    if (isHttpSuccess(result)) {
      handleStatus(result.body, false);
    } else {
      setStatus("error", "状态：停止导览失败", describeError(result));
      pollStatus();
    }
  }

  function onDialogueSwitchChanged() {
    if (state.suppressSwitchEvent) {
      return;
    }
    if (dialogueSwitch.checked) {
      startDialogue(false);
    } else {
      stopDialogue();
    }
  }

  async function startDialogue(force) {
    const baseUrl = currentBaseUrl();
    if (!baseUrl) {
      setSwitchChecked(false);
      setStatus("warn", "状态：未连接", "请输入 WSL/工控机 IP。");
      return;
    }
    const payload = { audio_source: "alsa" };
    if (force) {
      payload.force = true;
    }
    setStatus("warn", "状态：开启对话中", serviceDetailLine());
    const result = await requestJson(baseUrl, "POST", "/voice/dialogue/start", payload);
    updateLastRequest(result);
    if (isHttpSuccess(result)) {
      setSwitchChecked(true);
      handleStatus(result.body, false);
      pollStatus();
      return;
    }
    if (result.status === 409 && errorCode(result) === "guide_playing") {
      setSwitchChecked(false);
      showForceDialog("导览正在播放", "停止导览并开启对话模式？", () => startDialogue(true));
      setStatus("warn", "状态：导览正在播放", describeError(result));
      return;
    }
    setSwitchChecked(false);
    setStatus("error", "状态：开启对话失败", describeError(result));
    pollStatus();
  }

  async function stopDialogue() {
    const baseUrl = currentBaseUrl();
    if (!baseUrl) {
      setSwitchChecked(false);
      setStatus("warn", "状态：未连接", "请输入 WSL/工控机 IP。");
      return;
    }
    setStatus("warn", "状态：关闭对话中", serviceDetailLine());
    const result = await requestJson(baseUrl, "POST", "/voice/dialogue/stop", {});
    updateLastRequest(result);
    if (isHttpSuccess(result)) {
      setSwitchChecked(false);
      handleStatus(result.body, false);
    } else {
      setSwitchChecked(true);
      setStatus("error", "状态：关闭对话失败", describeError(result));
      pollStatus();
    }
  }

  function handleStatus(body, fromPoll) {
    const statusState = String(body.state || body.mode || "unknown");
    const dialogueRunning = Boolean(body.dialogue_running || statusState === "dialogue_active");
    const guidePlaying = Boolean(body.guide_playing || statusState === "guide_playing");
    setSwitchChecked(dialogueRunning);

    let level = "ok";
    if (statusState === "error") {
      level = "error";
    } else if (statusState !== "idle") {
      level = "warn";
    }

    let active = "空闲";
    if (dialogueRunning) {
      active = "对话中";
    } else if (guidePlaying) {
      active = body.active_scene_id ? "导览播放中：" + body.active_scene_id : "导览播放中";
    } else if (statusState === "error") {
      active = "错误";
    }

    let detail = active + " | " + serviceDetailLine();
    const lastError = String(body.last_error || "");
    if (lastError && lastError !== "null") {
      detail += "\n" + lastError;
    }
    setStatus(level, "状态：" + statusState, detail);
    if (!fromPoll) {
      renderScenes();
    }
  }

  function renderScenes() {
    sceneList.replaceChildren();
    sceneHeader.textContent = "导览景点 " + state.guideScenes.length + (state.backendDryRun ? "（dry-run）" : "");
    if (state.guideScenes.length === 0) {
      const empty = document.createElement("div");
      empty.className = "empty-scenes";
      empty.textContent = "尚未读取景点列表";
      sceneList.appendChild(empty);
      return;
    }
    for (const scene of state.guideScenes) {
      const button = document.createElement("button");
      button.className = "scene-button";
      button.type = "button";
      button.setAttribute("aria-label", "导览景点：" + scene.title);
      const enabled = scene.audioReady || state.backendDryRun;
      button.disabled = !enabled;
      button.appendChild(span("scene-title", scene.title || scene.id));
      if (scene.description) {
        button.appendChild(span("scene-description", scene.description));
      }
      const meta = [];
      if (scene.durationSeconds > 0) {
        meta.push(Math.round(scene.durationSeconds) + "s");
      }
      meta.push(scene.audioReady ? "音频就绪" : "音频未准备");
      button.appendChild(span("scene-meta", meta.join(" | ")));
      button.addEventListener("click", () => playGuide(scene, false));
      sceneList.appendChild(button);
    }
  }

  function parseGuideScenes(body) {
    const rawScenes = Array.isArray(body.scenes) ? body.scenes : [];
    return rawScenes
      .map((item) => ({
        id: String(item.id || ""),
        title: String(item.title || item.id || ""),
        description: String(item.description || ""),
        durationSeconds: Number(item.duration_s || 0),
        audioReady: Boolean(item.audio_ready),
      }))
      .filter((scene) => scene.id);
  }

  async function requestJson(baseUrl, method, path, body) {
    const requestId = randomRequestId();
    const headers = {
      Accept: "application/json",
      "X-Request-ID": requestId,
    };
    const options = { method, headers, cache: "no-store" };
    if (method === "POST") {
      headers["Content-Type"] = "application/json; charset=utf-8";
      options.body = JSON.stringify(body || {});
    }
    try {
      const response = await window.fetch(baseUrl + path, options);
      const text = await response.text();
      let payload = {};
      if (text) {
        payload = JSON.parse(text);
      }
      return { status: response.status, body: payload, transportError: null };
    } catch (error) {
      return {
        status: -1,
        body: {
          ok: false,
          request_id: requestId,
          error_code: "connection_failed",
          error: { code: "connection_failed", message: error && error.message ? error.message : String(error) },
        },
        transportError: error && error.name ? error.name + ": " + error.message : String(error),
      };
    }
  }

  function updateLastRequest(result) {
    if (result && result.body && result.body.request_id) {
      state.lastRequestId = String(result.body.request_id);
    }
  }

  function isHttpSuccess(result) {
    return Boolean(result && !result.transportError && result.status >= 200 && result.status < 300 && result.body.ok !== false);
  }

  function errorCode(result) {
    if (!result || !result.body) {
      return "";
    }
    return String(result.body.error_code || "");
  }

  function describeError(result) {
    if (!result) {
      return "未收到响应";
    }
    if (result.transportError) {
      return result.transportError;
    }
    const body = result.body || {};
    const code = errorCode(result);
    const requestId = body.request_id || state.lastRequestId || "";
    const message = body.error && body.error.message ? String(body.error.message) : "";
    let text = "HTTP " + result.status;
    if (code) {
      text += " | " + code;
    }
    if (requestId) {
      text += " | request_id=" + requestId;
    }
    if (message) {
      text += "\n" + message;
    }
    return text;
  }

  function serviceDetailLine() {
    let text = (state.backendDryRun ? "dry-run" : "real") + " | " + (currentBaseUrl() || "未设置地址");
    if (state.lastRequestId) {
      text += " | request_id=" + state.lastRequestId;
    }
    return text;
  }

  function requestLineSuffix() {
    return state.lastRequestId ? " | request_id=" + state.lastRequestId : "";
  }

  function setSwitchChecked(checked) {
    state.suppressSwitchEvent = true;
    dialogueSwitch.checked = Boolean(checked);
    state.suppressSwitchEvent = false;
  }

  function showForceDialog(title, message, onConfirm) {
    state.pendingForceAction = onConfirm;
    forceTitle.textContent = title;
    forceMessage.textContent = message;
    if (typeof forceDialog.showModal === "function") {
      forceDialog.showModal();
    } else if (window.confirm(title + "\n" + message)) {
      state.pendingForceAction = null;
      onConfirm();
    }
  }

  function setStatus(level, primary, detail) {
    const safeDetail = detail || "";
    statusText.textContent = safeDetail ? primary + "\n" + safeDetail : primary;
    statusText.classList.remove("status-ok", "status-warn", "status-error");
    statusText.classList.add("status-" + level);
  }

  function span(className, text) {
    const element = document.createElement("span");
    element.className = className;
    element.textContent = text;
    return element;
  }

  function randomRequestId() {
    if (window.crypto && typeof window.crypto.randomUUID === "function") {
      return window.crypto.randomUUID().replace(/-/g, "");
    }
    return String(Date.now()) + Math.random().toString(16).slice(2);
  }

  init();
}());
