(() => {
  const el = (id) => document.getElementById(id);

  const ISO_FREQS = [
    16, 20, 25, 31.5, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500,
    630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000,
    10000, 12500, 16000, 20000,
  ];

  const FREQ_LABELS = [
    "16", "20", "25", "31.5", "40", "50", "63", "80", "100", "125", "160",
    "200", "250", "315", "400", "500", "630", "800", "1k", "1.25k", "1.6k",
    "2k", "2.5k", "3.15k", "4k", "5k", "6.3k", "8k", "10k", "13k", "16k", "20k",
  ];

  const FINAL_MASTER_MIN_DB = -60;
  const FINAL_MASTER_MAX_DB = 18;
  const BAND_Q_MIN = 0.5;
  const BAND_Q_MAX = 12.0;
  const BAND_Q_DEFAULT = 4.32;

  const STORAGE_KEY = "bintoro_eq_presets_v1";
  const LEGACY_KEYS = [
    "bintoro_cawet_pro_presets_v1",
    "bintoro_audio_presets_v1",
    "bintoro_audio_presets",
    "cawet_audio_presets",
    "eq32_custom_presets",
  ];

  let audioCtx = null;
  let engineRunning = false;
  let currentStream = null;
  let sourceNode = null;
  let testOsc = null;
  let testGain = null;
  let testRunning = false;
  let isRefreshingDevices = false;

  // DSP Nodes
  let preGainNode = null;
  let micSumNode = null;
  let gateGainNode = null;
  let hpfNode = null;
  let lpfNode = null;
  let eqFilters = [];
  let subLowShelfNode = null;
  let subLpfNode = null;
  let subSubGainNode = null;
  let subSumNode = null;
  let masterPeqNodes = [];
  let compNode = null;
  let makeupGainNode = null;
  let limiterNode = null;
  let phaseNode = null;
  let masterGainNode = null;
  let finalMasterGainNode = null;
  let channelSplitter = null;
  let channelMerger = null;
  let inAnalyser = null;
  let outAnalyser = null;
  let rtaAnalyser = null;
  let mediaStreamDest = null;
  let outputAudioEl = null;

  // Parameter State
  let selectedBand = 15; // 500 Hz
  let eqRange = 12;
  let fbqEnabled = true;
  let rtaEnabled = true;
  let peakHoldEnabled = false;
  let eqBypassed = false;
  let gateEnabled = true;
  let compEnabled = true;
  let limiterEnabled = true;
  let phaseInverted = false;
  let activeSlot = "A";
  let hpfFreq = 20;
  let lpfFreq = 20000;
  let fineTrimPct = 0;
  let gateThreshDb = -50;
  let gateAttackMs = 5;
  let gateReleaseMs = 120;
  let preGainDb = 0;
  let compThreshDb = -18;
  let compRatioVal = 4.0;
  let compAttackMs = 10;
  let compMakeupDb = 0;
  let masterGainDb = 0;
  let finalMasterDb = 0;
  let finalMasterMuted = false;

  // State Subwoofer Bass Booster & Master Parametric EQ (Prametrix)
  let subBoostOn = true;
  let subPhaseInverted = false;
  let subFreq = 65;
  let subBoostDb = 4.0;
  let subLpfFreq = 95;
  let subPunchDb = 2.0;

  let masterPeqOn = true;
  const createDefaultMasterPeq = () => [
    { type: "lowshelf", freq: 75, gain: 1.5, q: 0.8 },
    { type: "peaking", freq: 260, gain: -1.0, q: 1.4 },
    { type: "peaking", freq: 3200, gain: 1.5, q: 1.2 },
    { type: "highshelf", freq: 11500, gain: 2.0, q: 0.9 },
  ];
  let masterPeqBands = createDefaultMasterPeq();

  // Logo LED Rhythm Mode: 0 = SPECTRUM, 1 = STROBE PULSE, 2 = OFF
  let logoLedMode = 0;
  const LOGO_LED_MODES = ["LED: SPECTRUM", "LED: PULSE", "LED: OFF"];

  // RTA Display Style Mode
  let rtaModeIndex = 0;
  const RTA_MODES = ["curve", "led-bar", "solid-bar", "mirror", "dots"];
  const RTA_LABELS = [
    "RTA: CURVE",
    "RTA: LED BAR",
    "RTA: SOLID BAR",
    "RTA: MIRROR",
    "RTA: DOTS",
  ];

  const createDefaultBands = () =>
    ISO_FREQS.map((freq) => ({
      freq,
      gain: 0,
      trimGain: 0,
      muted: false,
      q: BAND_Q_DEFAULT,
    }));

  let bands = createDefaultBands();
  let slotABands = createDefaultBands();
  let slotBBands = createDefaultBands();
  let peakHoldBins = new Float32Array(32).fill(-100);
  let smoothRtaBins = new Float32Array(32).fill(-95);

  const dbToLinear = (db) => Math.pow(10, db / 20);
  const linearToDb = (lin) => (lin <= 0.00001 ? -100 : 20 * Math.log10(lin));
  const clamp = (val, min, max) => Math.min(max, Math.max(min, val));

  // JUCE WebView2 Bridge Helper
  const isJuceHost = () =>
    Boolean(window.__JUCE__?.backend || window.chrome?.webview?.postMessage);

  function postToHost(payload) {
    if (!isJuceHost()) return;
    try {
      if (window.__JUCE__?.backend?.emitEvent) {
        window.__JUCE__.backend.emitEvent("cawetBridge", payload);
      } else if (window.chrome?.webview?.postMessage) {
        window.chrome.webview.postMessage(payload);
      }
    } catch (_) {}
  }

  function sendRoutingToHost() {
    postToHost({
      type: "routing",
      input: el("inputSelect")?.value || "",
      output: el("outputSelect")?.value || "",
      channelMode: el("outChannelMode")?.value || "stereo",
    });
  }

  function sendMasterToHost() {
    postToHost({
      type: "masterGain",
      db: finalMasterDb,
      muted: finalMasterMuted,
    });
  }

  function updateFinalMasterDsp() {
    if (!audioCtx || !finalMasterGainNode) return;
    const now = audioCtx.currentTime;
    const isPolLeft = finalMasterDb <= FINAL_MASTER_MIN_DB + 0.5;
    finalMasterGainNode.gain.cancelScheduledValues(now);
    if (finalMasterMuted || isPolLeft) {
      finalMasterGainNode.gain.setValueAtTime(0, now);
    } else {
      finalMasterGainNode.gain.setTargetAtTime(dbToLinear(finalMasterDb), now, 0.004);
    }
  }

  function syncFinalMasterLabel() {
    const valEl = el("finalMasterVal");
    if (!valEl || valEl.querySelector("input.inline-val-editor")) return;
    const isPolLeft = finalMasterDb <= FINAL_MASTER_MIN_DB + 0.5;
    if (finalMasterMuted) {
      valEl.textContent = "MUTED";
    } else if (isPolLeft) {
      valEl.textContent = "-inf dB (OFF)";
    } else {
      valEl.textContent = `${finalMasterDb >= 0 ? "+" : ""}${finalMasterDb.toFixed(1)} dB`;
    }
  }

  function updateFinalMasterKnobAngle() {
    const cap = el("finalMasterCap");
    if (!cap) return;
    let deg = 0;
    if (finalMasterDb <= 0) {
      const normLeft = clamp(
        (finalMasterDb - FINAL_MASTER_MIN_DB) / (0 - FINAL_MASTER_MIN_DB),
        0,
        1
      );
      deg = -135 + normLeft * 135;
    } else {
      const normRight = clamp(
        finalMasterDb / (FINAL_MASTER_MAX_DB - 0),
        0,
        1
      );
      deg = normRight * 135;
    }
    cap.style.transform = `rotate(${deg.toFixed(1)}deg)`;
  }

  function makeValueEditable(valId, getRaw, applyRaw, opts = {}) {
    const target = el(valId);
    if (!target || target.dataset.editBound === "1") return;
    target.dataset.editBound = "1";

    target.addEventListener("click", (e) => {
      e.preventDefault();
      e.stopPropagation();
      if (target.querySelector("input.inline-val-editor")) return;

      const prevText = target.textContent;
      const rawVal = getRaw();
      const input = document.createElement("input");
      input.type = "text";
      input.className = "inline-val-editor" + (opts.mini ? " mini" : "");
      input.value = String(rawVal);

      target.textContent = "";
      target.appendChild(input);
      input.focus();
      input.select();

      let finished = false;

      const commit = () => {
        if (finished) return;
        finished = true;
        let txt = input.value.trim().toLowerCase();
        txt = txt
          .replace(/db|hz|ms|%|q:|:/g, "")
          .replace(/\s+/g, "")
          .replace(",", ".");
        let mult = 1;
        if (txt.endsWith("k")) {
          mult = 1000;
          txt = txt.slice(0, -1);
        }
        const num = parseFloat(txt) * mult;
        target.textContent = prevText;
        if (!Number.isNaN(num)) {
          applyRaw(num);
        }
      };

      const cancel = () => {
        if (finished) return;
        finished = true;
        target.textContent = prevText;
      };

      input.addEventListener("keydown", (ke) => {
        if (ke.key === "Enter") {
          ke.preventDefault();
          commit();
        } else if (ke.key === "Escape") {
          ke.preventDefault();
          cancel();
        }
      });

      input.addEventListener("blur", commit);
      input.addEventListener("click", (ce) => ce.stopPropagation());
    });
  }

  function getAllSavedPresets() {
    const merged = {};
    try {
      const currentRaw = localStorage.getItem(STORAGE_KEY);
      if (currentRaw) {
        const parsed = JSON.parse(currentRaw);
        if (parsed && typeof parsed === "object") Object.assign(merged, parsed);
      }

      for (let i = 0; i < localStorage.length; i++) {
        const k = localStorage.key(i);
        if (!k || k === STORAGE_KEY) continue;
        if (
          LEGACY_KEYS.includes(k) ||
          k.toLowerCase().includes("bintoro") ||
          k.toLowerCase().includes("preset") ||
          k.toLowerCase().includes("cawet")
        ) {
          try {
            const obj = JSON.parse(localStorage.getItem(k) || "{}");
            if (obj && typeof obj === "object" && !Array.isArray(obj)) {
              Object.entries(obj).forEach(([pName, pVal]) => {
                if (pVal && Array.isArray(pVal.bands) && !merged[pName]) {
                  merged[pName] = pVal;
                }
              });
            }
          } catch (_) {}
        }
      }

      if (Object.keys(merged).length > 0) {
        localStorage.setItem(STORAGE_KEY, JSON.stringify(merged));
      }
    } catch (_) {}
    return merged;
  }

  function buildLedMeters() {
    ["inLedSegments", "outLedSegments"].forEach((containerId) => {
      const box = el(containerId);
      if (!box) return;
      box.innerHTML = "";
      for (let i = 0; i < 24; i++) {
        const seg = document.createElement("div");
        seg.className = "led-seg";
        box.appendChild(seg);
      }
    });

    ["logoLedTop", "logoLedBottom"].forEach((id) => {
      const strip = el(id);
      if (!strip) return;
      strip.innerHTML = "";
      for (let i = 0; i < 24; i++) {
        const dot = document.createElement("div");
        dot.className = "logo-led-dot";
        strip.appendChild(dot);
      }
    });

    ["logoLedLeft", "logoLedRight"].forEach((id) => {
      const vu = el(id);
      if (!vu) return;
      vu.innerHTML = "";
      for (let i = 0; i < 12; i++) {
        const seg = document.createElement("div");
        seg.className = "logo-side-seg";
        vu.appendChild(seg);
      }
    });
  }

  function updateLogoRhythmLeds(outDb) {
    const frame = el("logoLedFrame");
    const topStrip = el("logoLedTop");
    const botStrip = el("logoLedBottom");
    const leftVu = el("logoLedLeft");
    const rightVu = el("logoLedRight");
    if (!frame || !topStrip || !botStrip || !leftVu || !rightVu) return;

    if (logoLedMode === 2 || !engineRunning) {
      frame.style.setProperty("--beat-glow", "0");
      frame.style.borderColor = "#d4af37";
      for (let i = 0; i < 24; i++) {
        topStrip.children[i].className = "logo-led-dot";
        botStrip.children[i].className = "logo-led-dot";
      }
      for (let i = 0; i < 12; i++) {
        leftVu.children[i].className = "logo-side-seg";
        rightVu.children[i].className = "logo-side-seg";
      }
      return;
    }

    let bassEnergy = 0;
    for (let i = 0; i < 7; i++) {
      bassEnergy += clamp((smoothRtaBins[i] + 82) / 68, 0, 1);
    }
    bassEnergy /= 7;

    const levelNorm = clamp((outDb + 54) / 50, 0, 1);
    const beatIntensity = clamp(
      Math.pow(bassEnergy, 1.35) * 0.75 + levelNorm * 0.45,
      0,
      1
    );

    frame.style.setProperty("--beat-glow", beatIntensity.toFixed(3));
    frame.style.borderColor =
      beatIntensity > 0.78
        ? "#ff4d2e"
        : beatIntensity > 0.45
        ? "#ffae19"
        : "#d4af37";

    const activeSide = Math.round(beatIntensity * 12);
    for (let i = 0; i < 12; i++) {
      const cls =
        i < activeSide
          ? i >= 9
            ? "logo-side-seg lit-red"
            : "logo-side-seg lit-gold"
          : "logo-side-seg";
      leftVu.children[i].className = cls;
      rightVu.children[i].className = cls;
    }

    if (logoLedMode === 0) {
      for (let half = 0; half < 12; half++) {
        const bandIdx = Math.min(31, Math.floor((half / 12) * 32));
        const bNorm = clamp((smoothRtaBins[bandIdx] + 84) / 70, 0, 1);
        const lit = bNorm > 0.22;
        let colorCls = "logo-led-dot";
        if (lit) {
          if (bNorm > 0.82) colorCls += " lit-red";
          else if (bNorm > 0.6) colorCls += " lit-amber";
          else if (bNorm > 0.4) colorCls += " lit-green";
          else colorCls += " lit-cyan";
        }
        const leftIdx = 11 - half;
        const rightIdx = 12 + half;
        topStrip.children[leftIdx].className = colorCls;
        topStrip.children[rightIdx].className = colorCls;
        botStrip.children[leftIdx].className = colorCls;
        botStrip.children[rightIdx].className = colorCls;
      }
    } else {
      const spread = Math.round(beatIntensity * 12);
      for (let half = 0; half < 12; half++) {
        let colorCls = "logo-led-dot";
        if (half < spread) {
          if (half >= 9) colorCls += " lit-red";
          else if (half >= 6) colorCls += " lit-amber";
          else colorCls += " lit-cyan";
        }
        const leftIdx = 11 - half;
        const rightIdx = 12 + half;
        topStrip.children[leftIdx].className = colorCls;
        topStrip.children[rightIdx].className = colorCls;
        botStrip.children[leftIdx].className = colorCls;
        botStrip.children[rightIdx].className = colorCls;
      }
    }
  }

  function updateLedBar(containerId, dbVal) {
    const box = el(containerId);
    if (!box) return;
    const segs = box.children;
    const norm = clamp((dbVal + 60) / 60, 0, 1);
    const activeCount = Math.round(norm * segs.length);

    for (let i = 0; i < segs.length; i++) {
      segs[i].className = "led-seg";
      if (i < activeCount) {
        if (i >= 20) segs[i].classList.add("on-red");
        else if (i >= 15) segs[i].classList.add("on-yellow");
        else segs[i].classList.add("on-green");
      }
    }
  }

  function setBandFaderGain(idx, newGain) {
    const clamped = clamp(Number(newGain.toFixed(1)), -eqRange, eqRange);
    bands[idx].gain = clamped;
    selectBand(idx);
    applySingleBandDSP(idx);
    syncSingleFaderUI(idx);
    drawEqAndRta();
    postToHost({ type: "bandGain", band: idx, gain: clamped });
  }

  function setBandBandwidthQ(idx, newQ) {
    const clampedQ = clamp(Number(newQ.toFixed(2)), BAND_Q_MIN, BAND_Q_MAX);
    bands[idx].q = clampedQ;
    selectBand(idx);
    applySingleBandDSP(idx);
    syncSingleFaderUI(idx);
    drawEqAndRta();
    postToHost({ type: "bandQ", band: idx, q: clampedQ });
  }

  function build32FaderUI() {
    const grid = el("eq32Grid");
    if (!grid) return;
    grid.innerHTML = "";

    bands.forEach((band, idx) => {
      const strip = document.createElement("div");
      strip.className = "fader-strip" + (idx === selectedBand ? " selected" : "");
      strip.id = `faderStrip_${idx}`;

      const readout = document.createElement("div");
      readout.className = "gain-readout-mini editable-val";
      readout.id = `gainVal_${idx}`;
      readout.textContent = "0.0";
      readout.title = `Klik untuk edit gain fader ${FREQ_LABELS[idx]}`;

      const trackBox = document.createElement("div");
      trackBox.className = "fader-track-box";

      const slider = document.createElement("input");
      slider.type = "range";
      slider.className = "hw-fader";
      slider.id = `faderInput_${idx}`;
      slider.min = String(-eqRange);
      slider.max = String(eqRange);
      slider.step = "0.1";
      slider.value = String(band.gain);
      slider.title = `Band ${FREQ_LABELS[idx]} Hz — Drag atau gulir roda mouse (Shift untuk langkah 0.5 dB, klik ganda reset 0 dB)`;

      slider.addEventListener("input", (e) => {
        setBandFaderGain(idx, parseFloat(e.target.value));
      });

      slider.addEventListener("dblclick", (e) => {
        e.stopPropagation();
        setBandFaderGain(idx, 0);
      });

      const handleFaderWheel = (e) => {
        e.preventDefault();
        e.stopPropagation();
        const step = e.shiftKey ? 0.5 : 0.1;
        const dir = e.deltaY < 0 ? 1 : -1;
        setBandFaderGain(idx, bands[idx].gain + dir * step);
      };

      slider.addEventListener("wheel", handleFaderWheel, { passive: false });
      trackBox.addEventListener("wheel", handleFaderWheel, { passive: false });

      strip.addEventListener("click", () => {
        selectBand(idx);
      });

      const plate = document.createElement("div");
      plate.className = "freq-plate";
      plate.textContent = FREQ_LABELS[idx];

      const gainWrap = document.createElement("div");
      gainWrap.className = "band-gain-wrap";
      gainWrap.title = `Channel ${FREQ_LABELS[idx]} Bandwidth / Q (Klik ganda reset ${BAND_Q_DEFAULT}, klik angka untuk ketik manual)`;

      const gainKnob = document.createElement("div");
      gainKnob.className = "band-gain-knob";
      gainKnob.id = `bandGainKnob_${idx}`;

      const gainVal = document.createElement("span");
      gainVal.className = "band-gain-val editable-val";
      gainVal.id = `bandGainVal_${idx}`;
      gainVal.textContent = BAND_Q_DEFAULT.toFixed(2);

      const muteBtn = document.createElement("button");
      muteBtn.type = "button";
      muteBtn.className = "band-mute-btn";
      muteBtn.id = `bandMuteBtn_${idx}`;
      muteBtn.textContent = "MUTE";
      muteBtn.title = `Mute Channel ${FREQ_LABELS[idx]}`;

      muteBtn.addEventListener("click", (e) => {
        e.stopPropagation();
        bands[idx].muted = !bands[idx].muted;
        selectBand(idx);
        syncSingleFaderUI(idx);
        applySingleBandDSP(idx);
        drawEqAndRta();
        postToHost({ type: "bandMute", band: idx, muted: bands[idx].muted });
      });

      gainWrap.appendChild(gainKnob);
      gainWrap.appendChild(gainVal);
      gainWrap.appendChild(muteBtn);

      trackBox.appendChild(slider);
      strip.appendChild(readout);
      strip.appendChild(trackBox);
      strip.appendChild(plate);
      strip.appendChild(gainWrap);
      grid.appendChild(strip);

      bindRotaryKnob(
        `bandGainKnob_${idx}`,
        () => bands[idx].q ?? BAND_Q_DEFAULT,
        (v) => setBandBandwidthQ(idx, v),
        BAND_Q_MIN,
        BAND_Q_MAX,
        0.05,
        BAND_Q_DEFAULT
      );

      makeValueEditable(
        `gainVal_${idx}`,
        () => bands[idx].gain,
        (v) => {
          setBandFaderGain(idx, v);
        },
        { mini: true }
      );

      makeValueEditable(
        `bandGainVal_${idx}`,
        () => bands[idx].q ?? BAND_Q_DEFAULT,
        (v) => setBandBandwidthQ(idx, v),
        { mini: true }
      );

      syncSingleFaderUI(idx);
    });
  }

  function syncSingleFaderUI(idx) {
    const g = bands[idx].gain;
    const qVal = clamp(bands[idx].q ?? BAND_Q_DEFAULT, BAND_Q_MIN, BAND_Q_MAX);
    const isMuted = Boolean(bands[idx].muted);
    const strip = el(`faderStrip_${idx}`);
    const readout = el(`gainVal_${idx}`);
    const input = el(`faderInput_${idx}`);
    const gainKnob = el(`bandGainKnob_${idx}`);
    const gainVal = el(`bandGainVal_${idx}`);
    const muteBtn = el(`bandMuteBtn_${idx}`);

    if (strip) {
      strip.classList.toggle("band-muted", isMuted);
    }
    if (readout && !readout.querySelector("input.inline-val-editor")) {
      readout.textContent = isMuted ? "MUTE" : (g > 0 ? "+" : "") + g.toFixed(1);
      readout.style.color = isMuted ? "var(--fbq-red, #ef4444)" : "";
    }
    if (input) {
      input.min = String(-eqRange);
      input.max = String(eqRange);
      input.value = String(clamp(g, -eqRange, eqRange));
    }
    if (gainKnob) {
      updateKnobAngle(`bandGainKnob_${idx}`, qVal, BAND_Q_MIN, BAND_Q_MAX);
    }
    if (gainVal && !gainVal.querySelector("input.inline-val-editor")) {
      gainVal.textContent = `Q ${qVal.toFixed(2)}`;
      gainVal.style.color =
        Math.abs(qVal - BAND_Q_DEFAULT) > 0.02
          ? "var(--behringer-amber, #f59e0b)"
          : "var(--silkscreen, #9ca3af)";
    }
    if (muteBtn) {
      muteBtn.classList.toggle("active", isMuted);
    }
  }

  function selectBand(idx) {
    selectedBand = idx;
    document.querySelectorAll(".fader-strip").forEach((s, i) => {
      s.classList.toggle("selected", i === idx);
    });
    const band = bands[idx];
    const freqText =
      band.freq >= 1000
        ? `${(band.freq / 1000).toFixed(2).replace(/\.00$/, "")} kHz`
        : `${band.freq} Hz`;
    if (el("selBandInfo")) el("selBandInfo").textContent = freqText;
    if (el("selBandIdx")) el("selBandIdx").textContent = String(idx + 1);
    if (el("qVal") && !el("qVal").querySelector("input.inline-val-editor")) {
      el("qVal").textContent = band.q.toFixed(2);
    }
    updateKnobAngle("qCap", band.q, BAND_Q_MIN, BAND_Q_MAX);
  }

  function updateKnobAngle(capId, val, min, max) {
    const cap = el(capId);
    if (!cap) return;
    const norm = clamp((val - min) / (max - min), 0, 1);
    const deg = -135 + norm * 270;
    cap.style.transform = `rotate(${deg}deg)`;
  }

  function bindRotaryKnob(
    dialId,
    getVal,
    setVal,
    min,
    max,
    step = 0.1,
    defaultVal = null
  ) {
    const dial = el(dialId);
    if (!dial) return;

    let dragging = false;
    let startY = 0;
    let startVal = 0;

    const onMove = (e) => {
      if (!dragging) return;
      const clientY = e.touches ? e.touches[0].clientY : e.clientY;
      const dy = startY - clientY;
      const range = max - min;
      const raw = startVal + (dy / 120) * range;
      const stepped = Math.round(raw / step) * step;
      setVal(clamp(Number(stepped.toFixed(4)), min, max));
    };

    const onEnd = () => {
      if (!dragging) return;
      dragging = false;
      window.removeEventListener("pointermove", onMove);
      window.removeEventListener("pointerup", onEnd);
      window.removeEventListener("mousemove", onMove);
      window.removeEventListener("mouseup", onEnd);
    };

    const onStart = (e) => {
      e.preventDefault();
      e.stopPropagation();
      dragging = true;
      startY = e.touches ? e.touches[0].clientY : e.clientY;
      startVal = getVal();
      window.addEventListener("pointermove", onMove);
      window.addEventListener("pointerup", onEnd);
      window.addEventListener("mousemove", onMove);
      window.addEventListener("mouseup", onEnd);
    };

    dial.addEventListener("pointerdown", onStart);
    dial.addEventListener("mousedown", onStart);

    dial.addEventListener(
      "wheel",
      (e) => {
        e.preventDefault();
        e.stopPropagation();
        const dir = e.deltaY < 0 ? 1 : -1;
        const next = getVal() + dir * step;
        setVal(clamp(Number(next.toFixed(4)), min, max));
      },
      { passive: false }
    );

    if (defaultVal !== null) {
      dial.addEventListener("dblclick", (e) => {
        e.preventDefault();
        e.stopPropagation();
        setVal(defaultVal);
      });
    }
  }

  function syncSubAndMasterPeqUI() {
    if (el("subFreqVal") && !el("subFreqVal").querySelector("input.inline-val-editor")) {
      el("subFreqVal").textContent = `${subFreq} Hz`;
    }
    updateKnobAngle("subFreqCap", subFreq, 35, 110);

    if (el("subBoostVal") && !el("subBoostVal").querySelector("input.inline-val-editor")) {
      el("subBoostVal").textContent = `+${subBoostDb.toFixed(1)} dB`;
    }
    updateKnobAngle("subBoostCap", subBoostDb, 0, 15);

    if (el("subLpfVal") && !el("subLpfVal").querySelector("input.inline-val-editor")) {
      el("subLpfVal").textContent = `${subLpfFreq} Hz`;
    }
    updateKnobAngle("subLpfCap", subLpfFreq, 50, 160);

    if (el("subPunchVal") && !el("subPunchVal").querySelector("input.inline-val-editor")) {
      el("subPunchVal").textContent = `${subPunchDb >= 0 ? "+" : ""}${subPunchDb.toFixed(1)} dB`;
    }
    updateKnobAngle("subPunchCap", subPunchDb, -12, 12);

    const mpeqRanges = [
      { minF: 25, maxF: 250 },
      { minF: 120, maxF: 1200 },
      { minF: 800, maxF: 7500 },
      { minF: 4000, maxF: 18000 },
    ];

    masterPeqBands.forEach((b, idx) => {
      const n = idx + 1;
      const cfg = mpeqRanges[idx];
      if (el(`mpeq${n}GainVal`) && !el(`mpeq${n}GainVal`).querySelector("input.inline-val-editor")) {
        el(`mpeq${n}GainVal`).textContent = `${b.gain >= 0 ? "+" : ""}${b.gain.toFixed(1)} dB`;
      }
      updateKnobAngle(`mpeq${n}GainCap`, b.gain, -15, 15);

      if (el(`mpeq${n}FreqVal`) && !el(`mpeq${n}FreqVal`).querySelector("input.inline-val-editor")) {
        el(`mpeq${n}FreqVal`).textContent = b.freq >= 1000 ? `${(b.freq / 1000).toFixed(1)}k` : `${b.freq} Hz`;
      }
      updateKnobAngle(`mpeq${n}FreqCap`, b.freq, cfg.minF, cfg.maxF);

      if (el(`mpeq${n}QVal`) && !el(`mpeq${n}QVal`).querySelector("input.inline-val-editor")) {
        el(`mpeq${n}QVal`).textContent = b.q.toFixed(1);
      }
      updateKnobAngle(`mpeq${n}QCap`, b.q, 0.3, 8.0);
    });
  }

  function initAllKnobs() {
    const setGateThresh = (v) => {
      gateThreshDb = clamp(Math.round(v), -80, 0);
      if (el("gateThreshVal")) el("gateThreshVal").textContent = `${gateThreshDb} dB`;
      updateKnobAngle("gateThreshCap", gateThreshDb, -80, 0);
    };
    bindRotaryKnob("gateThreshKnob", () => gateThreshDb, setGateThresh, -80, 0, 1, -50);
    makeValueEditable("gateThreshVal", () => gateThreshDb, setGateThresh);

    const setGateAttack = (v) => {
      gateAttackMs = clamp(Math.round(v), 1, 100);
      if (el("gateAttackVal")) el("gateAttackVal").textContent = `${gateAttackMs} ms`;
      updateKnobAngle("gateAttackCap", gateAttackMs, 1, 100);
    };
    bindRotaryKnob("gateAttackKnob", () => gateAttackMs, setGateAttack, 1, 100, 1, 5);
    makeValueEditable("gateAttackVal", () => gateAttackMs, setGateAttack);

    const setGateRelease = (v) => {
      gateReleaseMs = clamp(Math.round(v), 20, 1000);
      if (el("gateReleaseVal")) el("gateReleaseVal").textContent = `${gateReleaseMs} ms`;
      updateKnobAngle("gateReleaseCap", gateReleaseMs, 20, 1000);
    };
    bindRotaryKnob("gateReleaseKnob", () => gateReleaseMs, setGateRelease, 20, 1000, 5, 120);
    makeValueEditable("gateReleaseVal", () => gateReleaseMs, setGateRelease);

    const setPreGain = (v) => {
      preGainDb = clamp(Number(v.toFixed(1)), -18, 18);
      if (el("preGainVal")) el("preGainVal").textContent = `${preGainDb >= 0 ? "+" : ""}${preGainDb.toFixed(1)} dB`;
      updateKnobAngle("preGainCap", preGainDb, -18, 18);
      applyAllFiltersToDSP();
    };
    bindRotaryKnob("preGainKnob", () => preGainDb, setPreGain, -18, 18, 0.5, 0);
    makeValueEditable("preGainVal", () => preGainDb, setPreGain);

    const setCompThresh = (v) => {
      compThreshDb = clamp(Math.round(v), -50, 0);
      if (el("compThreshVal")) el("compThreshVal").textContent = `${compThreshDb} dB`;
      updateKnobAngle("compThreshCap", compThreshDb, -50, 0);
      applyAllFiltersToDSP();
    };
    bindRotaryKnob("compThreshKnob", () => compThreshDb, setCompThresh, -50, 0, 1, -18);
    makeValueEditable("compThreshVal", () => compThreshDb, setCompThresh);

    const setCompRatio = (v) => {
      compRatioVal = clamp(Number(v.toFixed(1)), 1, 20);
      if (el("compRatioVal")) el("compRatioVal").textContent = `${compRatioVal.toFixed(1)} : 1`;
      updateKnobAngle("compRatioCap", compRatioVal, 1, 20);
      applyAllFiltersToDSP();
    };
    bindRotaryKnob("compRatioKnob", () => compRatioVal, setCompRatio, 1, 20, 0.5, 4.0);
    makeValueEditable("compRatioVal", () => compRatioVal, setCompRatio);

    const setCompAttack = (v) => {
      compAttackMs = clamp(Math.round(v), 1, 100);
      if (el("compAttackVal")) el("compAttackVal").textContent = `${compAttackMs} ms`;
      updateKnobAngle("compAttackCap", compAttackMs, 1, 100);
      applyAllFiltersToDSP();
    };
    bindRotaryKnob("compAttackKnob", () => compAttackMs, setCompAttack, 1, 100, 1, 10);
    makeValueEditable("compAttackVal", () => compAttackMs, setCompAttack);

    const setCompMakeup = (v) => {
      compMakeupDb = clamp(Number(v.toFixed(1)), -18, 18);
      if (el("compMakeupVal")) el("compMakeupVal").textContent = `${compMakeupDb >= 0 ? "+" : ""}${compMakeupDb.toFixed(1)} dB`;
      updateKnobAngle("compMakeupCap", compMakeupDb, -18, 18);
      applyAllFiltersToDSP();
    };
    bindRotaryKnob("compMakeupKnob", () => compMakeupDb, setCompMakeup, -18, 18, 0.5, 0);
    makeValueEditable("compMakeupVal", () => compMakeupDb, setCompMakeup);

    const setMasterGain = (v) => {
      masterGainDb = clamp(Number(v.toFixed(1)), -18, 18);
      if (el("masterGainVal")) el("masterGainVal").textContent = `${masterGainDb >= 0 ? "+" : ""}${masterGainDb.toFixed(1)} dB`;
      updateKnobAngle("masterGainCap", masterGainDb, -18, 18);
      applyAllFiltersToDSP();
    };
    bindRotaryKnob("masterGainKnob", () => masterGainDb, setMasterGain, -18, 18, 0.5, 0);
    makeValueEditable("masterGainVal", () => masterGainDb, setMasterGain);

    const setFinalMaster = (v) => {
      finalMasterDb = clamp(
        Number(v.toFixed(1)),
        FINAL_MASTER_MIN_DB,
        FINAL_MASTER_MAX_DB
      );
      syncFinalMasterLabel();
      updateFinalMasterKnobAngle();
      updateFinalMasterDsp();
      sendMasterToHost();
    };
    bindRotaryKnob(
      "finalMasterKnob",
      () => finalMasterDb,
      setFinalMaster,
      FINAL_MASTER_MIN_DB,
      FINAL_MASTER_MAX_DB,
      0.5,
      0
    );
    makeValueEditable("finalMasterVal", () => finalMasterDb, setFinalMaster);

    const setHpf = (v) => {
      hpfFreq = clamp(Math.round(v), 20, 400);
      if (el("hpfVal")) el("hpfVal").textContent = `${hpfFreq} Hz`;
      updateKnobAngle("hpfCap", hpfFreq, 20, 400);
      applyAllFiltersToDSP();
      drawEqAndRta();
    };
    bindRotaryKnob("hpfKnob", () => hpfFreq, setHpf, 20, 400, 1, 20);
    makeValueEditable("hpfVal", () => hpfFreq, setHpf);

    const setLpf = (v) => {
      lpfFreq = clamp(Math.round(v), 2000, 20000);
      if (el("lpfVal")) el("lpfVal").textContent = lpfFreq >= 1000 ? `${(lpfFreq / 1000).toFixed(1)} kHz` : `${lpfFreq} Hz`;
      updateKnobAngle("lpfCap", lpfFreq, 2000, 20000);
      applyAllFiltersToDSP();
      drawEqAndRta();
    };
    bindRotaryKnob("lpfKnob", () => lpfFreq, setLpf, 2000, 20000, 100, 20000);
    makeValueEditable("lpfVal", () => lpfFreq, setLpf);

    const setSelectedQ = (v) => {
      setBandBandwidthQ(selectedBand, v);
    };
    bindRotaryKnob("qKnob", () => bands[selectedBand].q, setSelectedQ, BAND_Q_MIN, BAND_Q_MAX, 0.05, BAND_Q_DEFAULT);
    makeValueEditable("qVal", () => bands[selectedBand].q, setSelectedQ);

    const setFineTrim = (v) => {
      fineTrimPct = clamp(Number(v.toFixed(1)), -10, 10);
      if (el("fineVal")) el("fineVal").textContent = `${fineTrimPct >= 0 ? "+" : ""}${fineTrimPct.toFixed(1)}%`;
      updateKnobAngle("fineCap", fineTrimPct, -10, 10);
      applyAllFiltersToDSP();
    };
    bindRotaryKnob("fineKnob", () => fineTrimPct, setFineTrim, -10, 10, 0.2, 0);
    makeValueEditable("fineVal", () => fineTrimPct, setFineTrim);

    const setSubFreq = (v) => {
      subFreq = clamp(Math.round(v), 35, 110);
      syncSubAndMasterPeqUI();
      applyAllFiltersToDSP();
      drawEqAndRta();
    };
    bindRotaryKnob("subFreqKnob", () => subFreq, setSubFreq, 35, 110, 1, 65);
    makeValueEditable("subFreqVal", () => subFreq, setSubFreq);

    const setSubBoost = (v) => {
      subBoostDb = clamp(Number(v.toFixed(1)), 0, 15);
      syncSubAndMasterPeqUI();
      applyAllFiltersToDSP();
      drawEqAndRta();
    };
    bindRotaryKnob("subBoostKnob", () => subBoostDb, setSubBoost, 0, 15, 0.5, 4.0);
    makeValueEditable("subBoostVal", () => subBoostDb, setSubBoost);

    const setSubLpf = (v) => {
      subLpfFreq = clamp(Math.round(v), 50, 160);
      syncSubAndMasterPeqUI();
      applyAllFiltersToDSP();
      drawEqAndRta();
    };
    bindRotaryKnob("subLpfKnob", () => subLpfFreq, setSubLpf, 50, 160, 1, 95);
    makeValueEditable("subLpfVal", () => subLpfFreq, setSubLpf);

    const setSubPunch = (v) => {
      subPunchDb = clamp(Number(v.toFixed(1)), -12, 12);
      syncSubAndMasterPeqUI();
      applyAllFiltersToDSP();
      drawEqAndRta();
    };
    bindRotaryKnob("subPunchKnob", () => subPunchDb, setSubPunch, -12, 12, 0.5, 2.0);
    makeValueEditable("subPunchVal", () => subPunchDb, setSubPunch);

    const mpeqRanges = [
      { minF: 25, maxF: 250, defF: 75, defG: 1.5, defQ: 0.8 },
      { minF: 120, maxF: 1200, defF: 260, defG: -1.0, defQ: 1.4 },
      { minF: 800, maxF: 7500, defF: 3200, defG: 1.5, defQ: 1.2 },
      { minF: 4000, maxF: 18000, defF: 11500, defG: 2.0, defQ: 0.9 },
    ];

    mpeqRanges.forEach((cfg, idx) => {
      const n = idx + 1;
      const setG = (v) => {
        masterPeqBands[idx].gain = clamp(Number(v.toFixed(1)), -15, 15);
        syncSubAndMasterPeqUI();
        applyAllFiltersToDSP();
        drawEqAndRta();
      };
      bindRotaryKnob(`mpeq${n}GainKnob`, () => masterPeqBands[idx].gain, setG, -15, 15, 0.5, cfg.defG);
      makeValueEditable(`mpeq${n}GainVal`, () => masterPeqBands[idx].gain, setG);

      const setF = (v) => {
        masterPeqBands[idx].freq = clamp(Math.round(v), cfg.minF, cfg.maxF);
        syncSubAndMasterPeqUI();
        applyAllFiltersToDSP();
        drawEqAndRta();
      };
      bindRotaryKnob(`mpeq${n}FreqKnob`, () => masterPeqBands[idx].freq, setF, cfg.minF, cfg.maxF, 5, cfg.defF);
      makeValueEditable(`mpeq${n}FreqVal`, () => masterPeqBands[idx].freq, setF, { mini: true });

      const setQ = (v) => {
        masterPeqBands[idx].q = clamp(Number(v.toFixed(2)), 0.3, 8.0);
        syncSubAndMasterPeqUI();
        applyAllFiltersToDSP();
        drawEqAndRta();
      };
      bindRotaryKnob(`mpeq${n}QKnob`, () => masterPeqBands[idx].q, setQ, 0.3, 8.0, 0.05, cfg.defQ);
      makeValueEditable(`mpeq${n}QVal`, () => masterPeqBands[idx].q, setQ, { mini: true });
    });

    updateKnobAngle("gateThreshCap", gateThreshDb, -80, 0);
    updateKnobAngle("gateAttackCap", gateAttackMs, 1, 100);
    updateKnobAngle("gateReleaseCap", gateReleaseMs, 20, 1000);
    updateKnobAngle("preGainCap", preGainDb, -18, 18);
    updateKnobAngle("compThreshCap", compThreshDb, -50, 0);
    updateKnobAngle("compRatioCap", compRatioVal, 1, 20);
    updateKnobAngle("compAttackCap", compAttackMs, 1, 100);
    updateKnobAngle("compMakeupCap", compMakeupDb, -18, 18);
    updateKnobAngle("masterGainCap", masterGainDb, -18, 18);
    updateFinalMasterKnobAngle();
    updateKnobAngle("hpfCap", hpfFreq, 20, 400);
    updateKnobAngle("lpfCap", lpfFreq, 2000, 20000);
    updateKnobAngle("qCap", bands[selectedBand].q, BAND_Q_MIN, BAND_Q_MAX);
    updateKnobAngle("fineCap", fineTrimPct, -10, 10);
    syncSubAndMasterPeqUI();
    syncFinalMasterLabel();
  }

  async function ensureAudioEngine() {
    if (isJuceHost()) {
      engineRunning = true;
      el("engineBtn")?.classList.add("on");
      sendRoutingToHost();
      sendMasterToHost();
      return;
    }

    if (!audioCtx) {
      const AudioContextClass = window.AudioContext || window.webkitAudioContext;
      audioCtx = new AudioContextClass({
        sampleRate: 48000,
        latencyHint: 0.005,
      });

      if (el("srBadge")) {
        const latMs = audioCtx.baseLatency
          ? ` | ${(audioCtx.baseLatency * 1000).toFixed(1)}ms`
          : "";
        el("srBadge").textContent = `${(audioCtx.sampleRate / 1000).toFixed(1)} kHz${latMs}`;
      }

      buildDspGraph();
    }

    if (audioCtx.state === "suspended") {
      await audioCtx.resume();
    }

    engineRunning = true;
    el("engineBtn")?.classList.add("on");
  }

  function buildDspGraph() {
    preGainNode = audioCtx.createGain();
    micSumNode = audioCtx.createGain();
    gateGainNode = audioCtx.createGain();

    hpfNode = audioCtx.createBiquadFilter();
    hpfNode.type = "highpass";
    hpfNode.Q.value = 0.707;

    lpfNode = audioCtx.createBiquadFilter();
    lpfNode.type = "lowpass";
    lpfNode.Q.value = 0.707;

    eqFilters = bands.map((b) => {
      const f = audioCtx.createBiquadFilter();
      f.type = "peaking";
      f.frequency.value = b.freq;
      f.Q.value = b.q;
      f.gain.value = 0;
      return f;
    });

    subLowShelfNode = audioCtx.createBiquadFilter();
    subLowShelfNode.type = "lowshelf";
    subLowShelfNode.frequency.value = subFreq;
    subLowShelfNode.gain.value = subBoostOn ? subBoostDb : 0;

    subLpfNode = audioCtx.createBiquadFilter();
    subLpfNode.type = "lowpass";
    subLpfNode.frequency.value = subLpfFreq;
    subLpfNode.Q.value = 0.85;

    subSubGainNode = audioCtx.createGain();
    subSubGainNode.gain.value = subBoostOn
      ? dbToLinear(subPunchDb) * (subPhaseInverted ? -1 : 1)
      : 0;

    subSumNode = audioCtx.createGain();
    subSumNode.gain.value = 1;

    masterPeqNodes = masterPeqBands.map((b) => {
      const f = audioCtx.createBiquadFilter();
      f.type = b.type;
      f.frequency.value = b.freq;
      f.Q.value = b.q;
      f.gain.value = masterPeqOn ? b.gain : 0;
      return f;
    });

    compNode = audioCtx.createDynamicsCompressor();
    compNode.knee.value = 6;
    compNode.release.value = 0.15;

    makeupGainNode = audioCtx.createGain();

    limiterNode = audioCtx.createDynamicsCompressor();
    limiterNode.threshold.value = -1.0;
    limiterNode.knee.value = 0;
    limiterNode.ratio.value = 20;
    limiterNode.attack.value = 0.001;
    limiterNode.release.value = 0.05;

    phaseNode = audioCtx.createGain();
    masterGainNode = audioCtx.createGain();

    finalMasterGainNode = audioCtx.createGain();
    const initPolLeft = finalMasterDb <= FINAL_MASTER_MIN_DB + 0.5;
    finalMasterGainNode.gain.value =
      finalMasterMuted || initPolLeft ? 0 : dbToLinear(finalMasterDb);

    channelSplitter = audioCtx.createChannelSplitter(2);
    channelMerger = audioCtx.createChannelMerger(2);

    inAnalyser = audioCtx.createAnalyser();
    inAnalyser.fftSize = 2048;

    outAnalyser = audioCtx.createAnalyser();
    outAnalyser.fftSize = 2048;

    rtaAnalyser = audioCtx.createAnalyser();
    rtaAnalyser.fftSize = 8192;
    rtaAnalyser.smoothingTimeConstant = 0.72;
    rtaAnalyser.minDecibels = -95;
    rtaAnalyser.maxDecibels = -5;

    preGainNode.connect(inAnalyser);
    micSumNode.connect(inAnalyser);
    preGainNode.connect(gateGainNode);
    micSumNode.connect(gateGainNode);

    gateGainNode.connect(hpfNode);
    hpfNode.connect(lpfNode);

    let prev = lpfNode;
    eqFilters.forEach((f) => {
      prev.connect(f);
      prev = f;
    });

    prev.connect(subLowShelfNode);
    subLowShelfNode.connect(subSumNode);

    prev.connect(subLpfNode);
    subLpfNode.connect(subSubGainNode);
    subSubGainNode.connect(subSumNode);

    let peqChain = subSumNode;
    masterPeqNodes.forEach((node) => {
      peqChain.connect(node);
      peqChain = node;
    });

    peqChain.connect(compNode);
    compNode.connect(makeupGainNode);
    makeupGainNode.connect(limiterNode);
    limiterNode.connect(phaseNode);
    phaseNode.connect(masterGainNode);

    masterGainNode.connect(finalMasterGainNode);

    finalMasterGainNode.connect(rtaAnalyser);
    finalMasterGainNode.connect(outAnalyser);
    finalMasterGainNode.connect(channelSplitter);

    channelSplitter.connect(channelMerger, 0, 0);
    channelSplitter.connect(channelMerger, 1, 1);

    if (!isJuceHost()) {
      channelMerger.connect(audioCtx.destination);
    }

    mediaStreamDest = audioCtx.createMediaStreamDestination();
    channelMerger.connect(mediaStreamDest);

    if (!outputAudioEl) {
      outputAudioEl = new Audio();
      outputAudioEl.autoplay = true;
      outputAudioEl.srcObject = mediaStreamDest.stream;
      outputAudioEl.muted = true;
    }

    applyAllFiltersToDSP();
    applyOutputChannelMode();
  }

  function applySingleBandDSP(idx) {
    if (!audioCtx || !eqFilters[idx]) return;
    const now = audioCtx.currentTime;
    const band = bands[idx];
    const fineFactor = 1 + fineTrimPct / 100;
    const qVal = clamp(band.q ?? BAND_Q_DEFAULT, BAND_Q_MIN, BAND_Q_MAX);
    const active = !eqBypassed && !band.muted;

    eqFilters[idx].frequency.setTargetAtTime(
      clamp(band.freq * fineFactor, 12, 22000),
      now,
      0.015
    );
    eqFilters[idx].Q.setTargetAtTime(qVal, now, 0.015);
    eqFilters[idx].gain.setTargetAtTime(active ? band.gain : 0, now, 0.015);
  }

  function applyAllFiltersToDSP() {
    if (!audioCtx) return;
    const now = audioCtx.currentTime;

    preGainNode?.gain.setTargetAtTime(dbToLinear(preGainDb), now, 0.015);
    hpfNode?.frequency.setTargetAtTime(hpfFreq, now, 0.015);
    lpfNode?.frequency.setTargetAtTime(lpfFreq, now, 0.015);

    bands.forEach((_, idx) => applySingleBandDSP(idx));

    if (subLowShelfNode && subLpfNode && subSubGainNode) {
      subLowShelfNode.frequency.setTargetAtTime(subFreq, now, 0.015);
      subLowShelfNode.gain.setTargetAtTime(subBoostOn ? subBoostDb : 0, now, 0.015);
      subLpfNode.frequency.setTargetAtTime(subLpfFreq, now, 0.015);
      const subPol = subPhaseInverted ? -1 : 1;
      subSubGainNode.gain.setTargetAtTime(
        subBoostOn ? dbToLinear(subPunchDb) * subPol : 0,
        now,
        0.015
      );
    }

    if (masterPeqNodes.length === 4) {
      masterPeqNodes.forEach((node, idx) => {
        const b = masterPeqBands[idx];
        node.frequency.setTargetAtTime(b.freq, now, 0.015);
        node.Q.setTargetAtTime(b.q, now, 0.015);
        node.gain.setTargetAtTime(masterPeqOn ? b.gain : 0, now, 0.015);
      });
    }

    if (compNode) {
      compNode.threshold.setTargetAtTime(compEnabled ? compThreshDb : 0, now, 0.015);
      compNode.ratio.setTargetAtTime(compEnabled ? compRatioVal : 1, now, 0.015);
      compNode.attack.setTargetAtTime(compAttackMs / 1000, now, 0.015);
    }

    makeupGainNode?.gain.setTargetAtTime(
      compEnabled ? dbToLinear(compMakeupDb) : 1,
      now,
      0.015
    );

    if (limiterNode) {
      limiterNode.threshold.setTargetAtTime(limiterEnabled ? -1.0 : 0, now, 0.015);
      limiterNode.ratio.setTargetAtTime(limiterEnabled ? 20 : 1, now, 0.015);
    }

    phaseNode?.gain.setTargetAtTime(phaseInverted ? -1 : 1, now, 0.015);
    masterGainNode?.gain.setTargetAtTime(dbToLinear(masterGainDb), now, 0.015);
    updateFinalMasterDsp();
  }

  function applyOutputChannelMode() {
    sendRoutingToHost();
    if (!audioCtx || !channelSplitter || !channelMerger) return;
    const mode = el("outChannelMode")?.value || "stereo";
    channelSplitter.disconnect();

    if (mode === "stereo") {
      channelSplitter.connect(channelMerger, 0, 0);
      channelSplitter.connect(channelMerger, 1, 1);
    } else if (mode === "mono") {
      channelSplitter.connect(channelMerger, 0, 0);
      channelSplitter.connect(channelMerger, 1, 0);
      channelSplitter.connect(channelMerger, 0, 1);
      channelSplitter.connect(channelMerger, 1, 1);
    } else if (mode === "left") {
      channelSplitter.connect(channelMerger, 0, 0);
      channelSplitter.connect(channelMerger, 0, 1);
    } else if (mode === "right") {
      channelSplitter.connect(channelMerger, 1, 0);
      channelSplitter.connect(channelMerger, 1, 1);
    }
  }

  async function refreshAudioDevices(syncOutput = false) {
    if (!navigator.mediaDevices?.enumerateDevices || isRefreshingDevices) return;
    isRefreshingDevices = true;
    try {
      const devices = await navigator.mediaDevices.enumerateDevices();
      const inSel = el("inputSelect");
      const outSel = el("outputSelect");
      const prevIn = inSel?.value || "browser-audio";
      const prevOut = outSel?.value || "";

      if (inSel) {
        inSel.innerHTML = `<option value="browser-audio">Browser Tab / System Audio (Loopback)</option>`;
        devices
          .filter((d) => d.kind === "audioinput")
          .forEach((d, idx) => {
            const opt = document.createElement("option");
            opt.value = d.deviceId;
            opt.textContent = d.label || `Audio Input ${idx + 1}`;
            inSel.appendChild(opt);
          });
        if ([...inSel.options].some((o) => o.value === prevIn)) {
          inSel.value = prevIn;
        }
      }

      if (outSel) {
        outSel.innerHTML = "";
        const audioOutputs = devices.filter((d) => d.kind === "audiooutput");
        const detectedLabels = audioOutputs.map((d) => d.label.toUpperCase());

        audioOutputs.forEach((d, idx) => {
          const opt = document.createElement("option");
          opt.value = d.deviceId;
          opt.textContent = d.label || `Audio Output ${idx + 1}`;
          outSel.appendChild(opt);
        });

        const virtualPairs = ["PLAYBACK 7/8", "PLAYBACK 9/10", "PLAYBACK 11/12"];
        virtualPairs.forEach((pair) => {
          const exists = detectedLabels.some((lbl) => lbl.includes(pair));
          if (!exists) {
            const opt = document.createElement("option");
            opt.value = `virtual:${pair}`;
            opt.textContent = `${pair} (Studio 4 PRO OTG)`;
            outSel.appendChild(opt);
          }
        });

        if (prevOut && [...outSel.options].some((o) => o.value === prevOut)) {
          outSel.value = prevOut;
        }
        if (syncOutput) {
          await updateOutputRouting();
        }
      }
    } catch (err) {
      if (el("routingStatus")) {
        el("routingStatus").textContent = `ERR SCAN I/O: ${err.message}`;
      }
    } finally {
      isRefreshingDevices = false;
    }
  }

  async function updateOutputRouting() {
    const outSel = el("outputSelect");
    const statusEl = el("routingStatus");
    if (!outSel || !statusEl) return;

    const val = outSel.value;
    const label = outSel.options[outSel.selectedIndex]?.textContent || "Default Output";

    sendRoutingToHost();

    if (isJuceHost()) {
      statusEl.textContent = `ASIO HOST ROUTING — ${label}`;
      return;
    }

    if (val.startsWith("virtual:")) {
      const pairName = val.replace("virtual:", "");
      statusEl.textContent = `AKTIFKAN ${pairName} (Studio 4 PRO OTG) DI WINDOWS SOUND (mmsys.cpl) AGAR MANDIRI`;
      return;
    }

    if (!audioCtx || !channelMerger) {
      statusEl.textContent = `READY — ${label} (Klik Engine untuk aktifkan DSP)`;
      return;
    }

    if (!val || val === "default") {
      try {
        channelMerger.disconnect(audioCtx.destination);
      } catch (_) {}
      channelMerger.connect(audioCtx.destination);
      if (outputAudioEl) outputAudioEl.muted = true;
      statusEl.textContent = `DIRECT LOW-LATENCY OUT — ${label}`;
      return;
    }

    if (outputAudioEl && typeof outputAudioEl.setSinkId === "function") {
      try {
        try {
          channelMerger.disconnect(audioCtx.destination);
        } catch (_) {}
        outputAudioEl.muted = false;
        if (outputAudioEl.sinkId !== val) {
          await outputAudioEl.setSinkId(val);
        }
        await outputAudioEl.play().catch(() => {});
        statusEl.textContent = `EXT OUT LOCKED — ${label}`;
      } catch (err) {
        channelMerger.connect(audioCtx.destination);
        if (outputAudioEl) outputAudioEl.muted = true;
        statusEl.textContent = `SINK ERROR — ${err.message}`;
      }
    } else {
      statusEl.textContent = `OUTPUT READY — ${label}`;
    }
  }

  async function connectInputSource() {
    await ensureAudioEngine();
    const inVal = el("inputSelect")?.value || "browser-audio";

    sendRoutingToHost();

    if (isJuceHost()) {
      await updateOutputRouting();
      return;
    }

    if (currentStream) {
      currentStream.getTracks().forEach((t) => t.stop());
      currentStream = null;
    }
    if (sourceNode) {
      try {
        sourceNode.disconnect();
      } catch (_) {}
      sourceNode = null;
    }

    try {
      if (inVal === "browser-audio") {
        const displayStream = await navigator.mediaDevices.getDisplayMedia({
          video: true,
          audio: {
            echoCancellation: false,
            noiseSuppression: false,
            autoGainControl: false,
            channelCount: 2,
            latency: 0.005,
          },
        });
        displayStream.getVideoTracks().forEach((vt) => vt.stop());
        currentStream = displayStream;
      } else {
        currentStream = await navigator.mediaDevices.getUserMedia({
          audio: {
            deviceId: { exact: inVal },
            echoCancellation: false,
            noiseSuppression: false,
            autoGainControl: false,
            googEchoCancellation: false,
            googNoiseSuppression: false,
            googAutoGainControl: false,
            channelCount: 2,
            sampleRate: 48000,
            latency: 0.005,
          },
        });
      }

      sourceNode = audioCtx.createMediaStreamSource(currentStream);
      sourceNode.connect(preGainNode);

      await refreshAudioDevices(false);
      await populateMicDevices();
      await updateOutputRouting();
    } catch (err) {
      if (el("routingStatus")) {
        el("routingStatus").textContent = `INPUT CANCELLED / ERR: ${err.message}`;
      }
    }
  }

  const inTimeData = new Float32Array(2048);
  const outTimeData = new Float32Array(2048);
  let rtaFreqData = null;
  let lastOutDb = -100;

  function computeRmsDb(buf) {
    let sum = 0;
    for (let i = 0; i < buf.length; i++) {
      sum += buf[i] * buf[i];
    }
    const rms = Math.sqrt(sum / buf.length);
    return linearToDb(rms);
  }

  function processMeterAndGate() {
    if (audioCtx && engineRunning && inAnalyser && outAnalyser) {
      inAnalyser.getFloatTimeDomainData(inTimeData);
      outAnalyser.getFloatTimeDomainData(outTimeData);

      const inDb = computeRmsDb(inTimeData);
      const outDb = computeRmsDb(outTimeData);
      lastOutDb = outDb;

      updateLedBar("inLedSegments", inDb);
      updateLedBar("outLedSegments", outDb);

      const inStr = inDb <= -95 ? "-inf" : inDb.toFixed(1);
      const outStr = outDb <= -95 ? "-inf" : outDb.toFixed(1);
      if (el("dbReadout")) {
        el("dbReadout").textContent = `IN: ${inStr} dB | OUT: ${outStr} dB`;
      }

      const now = audioCtx.currentTime;
      const badge = el("gateStateBadge");
      if (!gateEnabled) {
        gateGainNode.gain.setTargetAtTime(1, now, 0.01);
        if (badge) {
          badge.textContent = "GATE BYPASS";
          badge.className = "dyn-status-pill";
        }
      } else if (inDb >= gateThreshDb) {
        gateGainNode.gain.setTargetAtTime(1, now, Math.max(0.001, gateAttackMs / 1000));
        if (badge) {
          badge.textContent = "GATE OPEN";
          badge.className = "dyn-status-pill gate-open";
        }
      } else {
        gateGainNode.gain.setTargetAtTime(0, now, Math.max(0.01, gateReleaseMs / 1000));
        if (badge) {
          badge.textContent = "GATE CLOSED";
          badge.className = "dyn-status-pill";
        }
      }

      if (compNode && el("compGrBadge")) {
        const gr = compEnabled ? compNode.reduction : 0;
        el("compGrBadge").textContent = `GR: ${gr.toFixed(1)} dB`;
        el("compGrBadge").className =
          gr < -0.2 ? "dyn-status-pill comp-active" : "dyn-status-pill";
      }
    }

    tickMicFxGate(1);
    tickMicFxGate(2);
    drawEqAndRta();
    updateLogoRhythmLeds(lastOutDb);
    requestAnimationFrame(processMeterAndGate);
  }

  function computeEqCurveDbAtFreq(freq) {
    if (eqBypassed) return 0;
    let totalDb = 0;
    const fineFactor = 1 + fineTrimPct / 100;

    for (let i = 0; i < bands.length; i++) {
      const b = bands[i];
      if (b.muted || Math.abs(b.gain) < 0.01) continue;
      const fc = clamp(b.freq * fineFactor, 12, 22000);
      const oct = Math.log2(freq / fc);
      const q = clamp(b.q ?? BAND_Q_DEFAULT, BAND_Q_MIN, BAND_Q_MAX);
      totalDb += b.gain / (1 + Math.pow(oct * q * 1.4, 2));
    }

    if (subBoostOn && freq <= subLpfFreq * 1.4) {
      const subWeight = 1 / (1 + Math.pow(freq / Math.max(20, subFreq * 1.25), 4));
      totalDb += subBoostDb * subWeight;
    }

    if (masterPeqOn) {
      masterPeqBands.forEach((b) => {
        if (Math.abs(b.gain) < 0.01) return;
        const oct = Math.log2(freq / Math.max(10, b.freq));
        if (b.type === "lowshelf") {
          totalDb += b.gain / (1 + Math.pow(freq / Math.max(10, b.freq), 2));
        } else if (b.type === "highshelf") {
          totalDb += b.gain / (1 + Math.pow(Math.max(10, b.freq) / freq, 2));
        } else {
          totalDb += b.gain / (1 + Math.pow(oct * (b.q || 1) * 1.3, 2));
        }
      });
    }

    return clamp(totalDb, -eqRange, eqRange);
  }

  function drawEqAndRta() {
    const canvas = el("eqCanvas");
    if (!canvas) return;
    const ctx = canvas.getContext("2d");
    const w = canvas.width;
    const h = canvas.height;

    ctx.clearRect(0, 0, w, h);

    ctx.strokeStyle = "#1c222b";
    ctx.lineWidth = 1;
    for (let g = -12; g <= 12; g += 6) {
      const y = h / 2 - (g / eqRange) * (h * 0.4);
      ctx.beginPath();
      ctx.moveTo(0, y);
      ctx.lineTo(w, y);
      ctx.stroke();
    }

    const minLog = Math.log10(16);
    const maxLog = Math.log10(22000);
    const freqToX = (f) =>
      ((Math.log10(clamp(f, 16, 22000)) - minLog) / (maxLog - minLog)) * w;

    if (audioCtx && engineRunning && rtaAnalyser) {
      if (!rtaFreqData || rtaFreqData.length !== rtaAnalyser.frequencyBinCount) {
        rtaFreqData = new Float32Array(rtaAnalyser.frequencyBinCount);
      }
      rtaAnalyser.getFloatFrequencyData(rtaFreqData);
      const nyquist = audioCtx.sampleRate / 2;
      const binSize = nyquist / rtaFreqData.length;

      let avgEnergy = 0;
      const bandEnergies = new Float32Array(32);

      ISO_FREQS.forEach((freq, idx) => {
        const lowF = freq / 1.122;
        const highF = freq * 1.122;
        const startBin = clamp(Math.floor(lowF / binSize), 1, rtaFreqData.length - 1);
        const endBin = clamp(Math.ceil(highF / binSize), startBin, rtaFreqData.length - 1);
        let maxDb = -100;
        for (let b = startBin; b <= endBin; b++) {
          if (rtaFreqData[b] > maxDb) maxDb = rtaFreqData[b];
        }
        smoothRtaBins[idx] = smoothRtaBins[idx] * 0.45 + maxDb * 0.55;
        bandEnergies[idx] = smoothRtaBins[idx];
        avgEnergy += bandEnergies[idx];

        if (peakHoldEnabled) {
          if (bandEnergies[idx] > peakHoldBins[idx]) peakHoldBins[idx] = bandEnergies[idx];
          else peakHoldBins[idx] -= 0.18;
        } else {
          peakHoldBins[idx] = bandEnergies[idx];
        }
      });

      avgEnergy /= 32;

      ISO_FREQS.forEach((_, idx) => {
        const strip = el(`faderStrip_${idx}`);
        if (!strip) return;
        const isHot =
          fbqEnabled && bandEnergies[idx] > avgEnergy + 9.0 && bandEnergies[idx] > -56;
        strip.classList.toggle("fbq-hot", isHot);
      });

      if (rtaEnabled) {
        const mode = RTA_MODES[rtaModeIndex];
        const barSlot = w / 32;
        const barWidth = barSlot * 0.68;
        const gapOffset = (barSlot - barWidth) / 2;

        if (mode === "curve") {
          const points = ISO_FREQS.map((freq, idx) => {
            const x = freqToX(freq);
            const norm = clamp((bandEnergies[idx] + 86) / 76, 0, 1);
            const y = h - 10 - norm * (h - 22);
            return { x, y };
          });

          const grad = ctx.createLinearGradient(0, 0, 0, h);
          grad.addColorStop(0, "rgba(56, 189, 248, 0.38)");
          grad.addColorStop(0.7, "rgba(56, 189, 248, 0.12)");
          grad.addColorStop(1, "rgba(56, 189, 248, 0.0)");

          ctx.beginPath();
          ctx.moveTo(points[0].x, h);
          points.forEach((pt) => ctx.lineTo(pt.x, pt.y));
          ctx.lineTo(points[points.length - 1].x, h);
          ctx.closePath();
          ctx.fillStyle = grad;
          ctx.fill();

          ctx.beginPath();
          points.forEach((pt, idx) => {
            if (idx === 0) ctx.moveTo(pt.x, pt.y);
            else ctx.lineTo(pt.x, pt.y);
          });
          ctx.strokeStyle = "#38bdf8";
          ctx.lineWidth = 2.2;
          ctx.stroke();
        } else if (mode === "led-bar") {
          const maxSegs = 18;
          const segH = (h - 14) / maxSegs;
          for (let i = 0; i < 32; i++) {
            const norm = clamp((bandEnergies[i] + 86) / 76, 0, 1);
            const litSegs = Math.round(norm * maxSegs);
            const x = i * barSlot + gapOffset;
            for (let s = 0; s < litSegs; s++) {
              const ratio = s / maxSegs;
              if (ratio > 0.8) ctx.fillStyle = "#ff2438";
              else if (ratio > 0.6) ctx.fillStyle = "#ffd000";
              else ctx.fillStyle = "#18e65a";
              const y = h - 6 - (s + 1) * segH;
              ctx.fillRect(x, y + 1, barWidth, segH - 2.5);
            }
          }
        } else if (mode === "solid-bar") {
          const grad = ctx.createLinearGradient(0, h, 0, 0);
          grad.addColorStop(0, "#18e65a");
          grad.addColorStop(0.6, "#1ce8ff");
          grad.addColorStop(1, "#ff9d00");
          ctx.fillStyle = grad;
          for (let i = 0; i < 32; i++) {
            const norm = clamp((bandEnergies[i] + 86) / 76, 0, 1);
            const barH = norm * (h - 18);
            ctx.fillRect(i * barSlot + gapOffset, h - 6 - barH, barWidth, barH);
          }
        } else if (mode === "mirror") {
          const midY = h / 2;
          const grad = ctx.createLinearGradient(0, 0, 0, h);
          grad.addColorStop(0, "#ff9d00");
          grad.addColorStop(0.5, "#1ce8ff");
          grad.addColorStop(1, "#ff9d00");
          ctx.fillStyle = grad;
          for (let i = 0; i < 32; i++) {
            const norm = clamp((bandEnergies[i] + 86) / 76, 0, 1);
            const halfH = norm * (midY - 8);
            ctx.fillRect(i * barSlot + gapOffset, midY - halfH, barWidth, halfH * 2);
          }
        } else if (mode === "dots") {
          for (let i = 0; i < 32; i++) {
            const norm = clamp((bandEnergies[i] + 86) / 76, 0, 1);
            const x = i * barSlot + barSlot / 2;
            const y = h - 10 - norm * (h - 22);
            ctx.fillStyle = norm > 0.78 ? "#ff2438" : "#1ce8ff";
            ctx.beginPath();
            ctx.arc(x, y, 4.5, 0, Math.PI * 2);
            ctx.fill();
          }
        }

        if (peakHoldEnabled) {
          ctx.beginPath();
          ISO_FREQS.forEach((freq, idx) => {
            const x = freqToX(freq);
            const norm = clamp((peakHoldBins[idx] + 86) / 76, 0, 1);
            const y = h - 10 - norm * (h - 22);
            if (idx === 0) ctx.moveTo(x, y);
            else ctx.lineTo(x, y);
          });
          ctx.strokeStyle = "rgba(245, 158, 11, 0.85)";
          ctx.lineWidth = 1.4;
          ctx.stroke();
        }
      }
    }
  }

  function syncAllUI() {
    bands.forEach((_, idx) => syncSingleFaderUI(idx));
    selectBand(selectedBand);
    if (el("hpfVal")) el("hpfVal").textContent = `${Math.round(hpfFreq)} Hz`;
    if (el("lpfVal")) {
      el("lpfVal").textContent =
        lpfFreq >= 1000 ? `${(lpfFreq / 1000).toFixed(1)} kHz` : `${Math.round(lpfFreq)} Hz`;
    }
    updateKnobAngle("hpfCap", hpfFreq, 20, 400);
    updateKnobAngle("lpfCap", lpfFreq, 2000, 20000);
    syncSubAndMasterPeqUI();
    drawEqAndRta();
  }

  function loadCustomPresetsDropdown() {
    const sel = el("presetSelect");
    if (!sel) return;
    [...sel.options].forEach((opt) => {
      if (opt.value.startsWith("custom:")) opt.remove();
    });
    const saved = getAllSavedPresets();
    Object.keys(saved).forEach((name) => {
      const opt = document.createElement("option");
      opt.value = `custom:${name}`;
      opt.textContent = `User: ${name}`;
      sel.appendChild(opt);
    });
  }

  function applyPreset(val) {
    if (val.startsWith("custom:")) {
      const name = val.replace("custom:", "");
      const saved = getAllSavedPresets();
      if (saved[name]) {
        const loadedBands = JSON.parse(JSON.stringify(saved[name].bands));
        bands = loadedBands.map((b, idx) => ({
          freq: b.freq ?? ISO_FREQS[idx],
          gain: b.gain ?? 0,
          trimGain: b.trimGain ?? 0,
          muted: Boolean(b.muted),
          q: clamp(b.q ?? BAND_Q_DEFAULT, BAND_Q_MIN, BAND_Q_MAX),
        }));
        hpfFreq = saved[name].hpf ?? 20;
        lpfFreq = saved[name].lpf ?? 20000;
        if (saved[name].sub) {
          subBoostOn = saved[name].sub.on ?? true;
          subPhaseInverted = saved[name].sub.phaseInv ?? false;
          subFreq = saved[name].sub.freq ?? 65;
          subBoostDb = saved[name].sub.boost ?? 4.0;
          subLpfFreq = saved[name].sub.lpf ?? 95;
          subPunchDb = saved[name].sub.punch ?? 2.0;
        }
        if (Array.isArray(saved[name].masterPeq) && saved[name].masterPeq.length === 4) {
          masterPeqBands = JSON.parse(JSON.stringify(saved[name].masterPeq));
        }
      }
    } else if (val === "flat") {
      bands = createDefaultBands();
      hpfFreq = 20;
      lpfFreq = 20000;
      subBoostDb = 0;
      subPunchDb = 0;
      masterPeqBands = createDefaultMasterPeq().map((b) => ({ ...b, gain: 0 }));
    } else if (val === "vocal") {
      bands = createDefaultBands();
      hpfFreq = 90;
      lpfFreq = 18000;
      bands[10].gain = -2.5;
      bands[12].gain = -3.0;
      bands[22].gain = 2.5;
      bands[25].gain = 3.5;
      bands[28].gain = 2.0;
      subFreq = 65;
      subBoostDb = 2.5;
      subLpfFreq = 85;
      subPunchDb = 0.0;
      masterPeqBands = [
        { type: "lowshelf", freq: 85, gain: -1.0, q: 0.8 },
        { type: "peaking", freq: 240, gain: -2.0, q: 1.5 },
        { type: "peaking", freq: 3100, gain: 2.5, q: 1.2 },
        { type: "highshelf", freq: 11000, gain: 2.5, q: 0.9 },
      ];
    } else if (val === "foh") {
      bands = createDefaultBands();
      hpfFreq = 35;
      lpfFreq = 19000;
      bands[4].gain = 3.0;
      bands[6].gain = 2.5;
      bands[13].gain = -3.0;
      bands[24].gain = 2.0;
      bands[29].gain = 3.0;
      subFreq = 60;
      subBoostDb = 5.5;
      subLpfFreq = 95;
      subPunchDb = 3.0;
      masterPeqBands = [
        { type: "lowshelf", freq: 70, gain: 2.5, q: 0.8 },
        { type: "peaking", freq: 280, gain: -2.0, q: 1.5 },
        { type: "peaking", freq: 2900, gain: 2.0, q: 1.3 },
        { type: "highshelf", freq: 11500, gain: 2.5, q: 0.9 },
      ];
    } else if (val === "bass") {
      bands = createDefaultBands();
      hpfFreq = 25;
      lpfFreq = 16000;
      bands[3].gain = 4.5;
      bands[5].gain = 5.5;
      bands[7].gain = 3.0;
      bands[14].gain = -2.5;
      subFreq = 58;
      subBoostDb = 8.5;
      subLpfFreq = 105;
      subPunchDb = 4.5;
      masterPeqBands = [
        { type: "lowshelf", freq: 65, gain: 4.0, q: 0.75 },
        { type: "peaking", freq: 250, gain: -2.5, q: 1.5 },
        { type: "peaking", freq: 3500, gain: 2.0, q: 1.2 },
        { type: "highshelf", freq: 12000, gain: 3.0, q: 0.85 },
      ];
    } else if (val === "feedback") {
      bands = createDefaultBands();
      hpfFreq = 80;
      lpfFreq = 16000;
      [11, 16, 19, 23, 26].forEach((i) => {
        bands[i].gain = -5.5;
        bands[i].q = 8.5;
      });
    }

    el("subBoostBypassBtn")?.classList.toggle("active-amber", subBoostOn);
    el("subPhaseInvBtn")?.classList.toggle("active-red", subPhaseInverted);
    el("masterPeqBypassBtn")?.classList.toggle("active-amber", masterPeqOn);

    syncAllUI();
    applyAllFiltersToDSP();

    bands.forEach((b, idx) => {
      postToHost({ type: "bandGain", band: idx, gain: b.gain });
      postToHost({ type: "bandQ", band: idx, q: b.q });
      postToHost({ type: "bandMute", band: idx, muted: b.muted });
    });
  }

  const micState = {
    1: {
      active: false, pad: false, phantom: false, peqEnabled: true, gainDb: 0,
      hpfFreq: 80, lowGain: 0, lowFreq: 120, lowQ: 1.2, midGain: 0, midFreq: 1200,
      midQ: 1.8, highGain: 0, highFreq: 6500, highQ: 1.0, stream: null, source: null,
      splitter: null, preampGain: null, hpfNode: null, lowNode: null, midNode: null,
      highNode: null, fxOut: null, monoMerger: null,
    },
    2: {
      active: false, pad: false, phantom: false, peqEnabled: true, gainDb: 0,
      hpfFreq: 80, lowGain: 0, lowFreq: 120, lowQ: 1.2, midGain: 0, midFreq: 1200,
      midQ: 1.8, highGain: 0, highFreq: 6500, highQ: 1.0, stream: null, source: null,
      splitter: null, preampGain: null, hpfNode: null, lowNode: null, midNode: null,
      highNode: null, fxOut: null, monoMerger: null,
    },
  };

  const micFxState = {
    1: { fxOn: true, gateOn: true, gateThresh: -55, compOn: true, compRatio: 3.0, revOn: false, revMix: 0.15, env: 1 },
    2: { fxOn: true, gateOn: true, gateThresh: -55, compOn: true, compRatio: 3.0, revOn: false, revMix: 0.15, env: 1 },
  };

  const micFxNodes = {
    1: { gate: null, comp: null, rev: null, dry: null, wet: null, analyser: null, buf: null, out: null },
    2: { gate: null, comp: null, rev: null, dry: null, wet: null, analyser: null, buf: null, out: null },
  };

  function makeMicImpulse(ctx, sec = 1.5, decay = 2.4) {
    const len = Math.max(1, Math.floor(ctx.sampleRate * sec));
    const ir = ctx.createBuffer(2, len, ctx.sampleRate);
    for (let ch = 0; ch < 2; ch++) {
      const d = ir.getChannelData(ch);
      for (let i = 0; i < len; i++) {
        d[i] = (Math.random() * 2 - 1) * Math.pow(1 - i / len, decay);
      }
    }
    return ir;
  }

  function syncMicFxUI(ch) {
    const s = micFxState[ch];
    const fxBtn = el(`mic${ch}FxBypassBtn`);
    const gBtn = el(`mic${ch}GateOnBtn`);
    const cBtn = el(`mic${ch}CompOnBtn`);
    const rBtn = el(`mic${ch}RevOnBtn`);
    if (fxBtn) {
      fxBtn.classList.toggle("active-green", s.fxOn);
      fxBtn.innerHTML = `<span class="btn-led"></span>${s.fxOn ? "FX ON" : "FX BYP"}`;
    }
    if (gBtn) {
      gBtn.classList.toggle("active-green", s.gateOn);
      gBtn.textContent = s.gateOn ? "ON" : "OFF";
    }
    if (cBtn) {
      cBtn.classList.toggle("active-amber", s.compOn);
      cBtn.textContent = s.compOn ? "ON" : "OFF";
    }
    if (rBtn) {
      rBtn.classList.toggle("active-amber", s.revOn);
      rBtn.textContent = s.revOn ? "ON" : "OFF";
    }
    if (el(`mic${ch}GateVal`)) el(`mic${ch}GateVal`).textContent = `${Math.round(s.gateThresh)} dB`;
    if (el(`mic${ch}CompVal`)) el(`mic${ch}CompVal`).textContent = `${s.compRatio.toFixed(1)}:1`;
    if (el(`mic${ch}RevVal`)) el(`mic${ch}RevVal`).textContent = `${Math.round(s.revMix * 100)}%`;
    updateKnobAngle(`mic${ch}GateCap`, s.gateThresh, -80, -20);
    updateKnobAngle(`mic${ch}CompCap`, s.compRatio, 1, 12);
    updateKnobAngle(`mic${ch}RevCap`, s.revMix, 0, 0.75);
  }

  function applyMicFxDSP(ch) {
    const s = micFxState[ch];
    const n = micFxNodes[ch];
    if (!audioCtx || !n.comp || !n.dry || !n.wet) return;
    const now = audioCtx.currentTime;
    n.comp.ratio.setTargetAtTime(s.fxOn && s.compOn ? s.compRatio : 1, now, 0.02);
    n.dry.gain.setTargetAtTime(1, now, 0.02);
    n.wet.gain.setTargetAtTime(s.fxOn && s.revOn ? s.revMix : 0, now, 0.02);
  }

  function wireMicFxChain(ch, srcNode, outNode) {
    const n = micFxNodes[ch];
    if (!n.gate) {
      n.gate = audioCtx.createGain();
      n.comp = audioCtx.createDynamicsCompressor();
      n.rev = audioCtx.createConvolver();
      n.rev.buffer = makeMicImpulse(audioCtx);
      n.dry = audioCtx.createGain();
      n.wet = audioCtx.createGain();
      n.analyser = audioCtx.createAnalyser();
      n.analyser.fftSize = 512;
      n.buf = new Float32Array(n.analyser.fftSize);
      n.comp.threshold.value = -24;
      n.comp.knee.value = 18;
      n.comp.attack.value = 0.008;
      n.comp.release.value = 0.18;
    }
    [srcNode, n.gate, n.comp, n.dry, n.rev, n.wet].forEach((x) => {
      try { x.disconnect(); } catch (_) {}
    });
    srcNode.connect(n.analyser);
    srcNode.connect(n.gate);
    n.gate.connect(n.comp);
    n.comp.connect(n.dry);
    n.dry.connect(outNode);
    n.comp.connect(n.rev);
    n.rev.connect(n.wet);
    n.wet.connect(outNode);
    applyMicFxDSP(ch);
  }

  function tickMicFxGate(ch) {
    const s = micFxState[ch];
    const n = micFxNodes[ch];
    if (!audioCtx || !n.gate || !n.analyser) return;
    if (!s.fxOn || !s.gateOn) {
      n.gate.gain.setTargetAtTime(1, audioCtx.currentTime, 0.015);
      return;
    }
    n.analyser.getFloatTimeDomainData(n.buf);
    let sum = 0;
    for (let i = 0; i < n.buf.length; i++) sum += n.buf[i] * n.buf[i];
    const db = linearToDb(Math.sqrt(sum / n.buf.length));
    const target = db >= s.gateThresh ? 1 : 0.02;
    s.env += (target - s.env) * (target > s.env ? 0.45 : 0.08);
    n.gate.gain.setTargetAtTime(s.env, audioCtx.currentTime, 0.01);
  }

  function sendMicToHost(ch) {
    const st = micState[ch];
    postToHost({
      type: "mic",
      ch,
      active: st.active,
      gainDb: st.gainDb,
      pad: st.pad,
      monoMode: parseInt(el(`mic${ch}ChannelSelect`)?.value || "0", 10),
    });
  }

  function updateMicPreampGain(ch) {
    const st = micState[ch];
    const valEl = el(`mic${ch}GainVal`);
    const effectiveDb = st.gainDb - (st.pad ? 20 : 0);
    updateKnobAngle(`mic${ch}GainCap`, st.gainDb, -24, 24);
    if (valEl && !valEl.querySelector("input.inline-val-editor")) {
      valEl.textContent = `${effectiveDb >= 0 ? "+" : ""}${effectiveDb.toFixed(1)} dB`;
    }
    if (audioCtx && st.preampGain) {
      st.preampGain.gain.setTargetAtTime(
        st.active ? dbToLinear(effectiveDb) : 0,
        audioCtx.currentTime,
        0.005
      );
    }
  }

  function updateMicParametricDSP(ch) {
    const st = micState[ch];
    if (!audioCtx || !st.hpfNode) return;
    const now = audioCtx.currentTime;
    const active = st.peqEnabled;

    st.hpfNode.frequency.setTargetAtTime(active ? st.hpfFreq : 10, now, 0.005);
    st.lowNode.frequency.setTargetAtTime(st.lowFreq, now, 0.005);
    st.lowNode.Q.setTargetAtTime(st.lowQ, now, 0.005);
    st.lowNode.gain.setTargetAtTime(active ? st.lowGain : 0, now, 0.005);
    st.midNode.frequency.setTargetAtTime(st.midFreq, now, 0.005);
    st.midNode.Q.setTargetAtTime(st.midQ, now, 0.005);
    st.midNode.gain.setTargetAtTime(active ? st.midGain : 0, now, 0.005);
    st.highNode.frequency.setTargetAtTime(st.highFreq, now, 0.005);
    st.highNode.Q.setTargetAtTime(st.highQ, now, 0.005);
    st.highNode.gain.setTargetAtTime(active ? st.highGain : 0, now, 0.005);
  }

  function syncMicPotentiometersUI(ch) {
    const st = micState[ch];
    updateMicPreampGain(ch);

    const hpfEl = el(`mic${ch}HpfVal`);
    if (hpfEl && !hpfEl.querySelector("input.inline-val-editor")) {
      hpfEl.textContent = `${Math.round(st.hpfFreq)} Hz`;
    }
    updateKnobAngle(`mic${ch}HpfCap`, st.hpfFreq, 20, 300);

    ["Low", "Mid", "High"].forEach((bandKey) => {
      const lower = bandKey.toLowerCase();
      const g = st[`${lower}Gain`];
      const f = st[`${lower}Freq`];
      const q = st[`${lower}Q`];

      const faderEl = el(`mic${ch}${bandKey}GainFader`);
      if (faderEl) faderEl.value = String(g);

      const gainEl = el(`mic${ch}${bandKey}GainVal`);
      if (gainEl && !gainEl.querySelector("input.inline-val-editor")) {
        gainEl.textContent = `${g > 0 ? "+" : ""}${g.toFixed(1)} dB`;
      }

      const freqEl = el(`mic${ch}${bandKey}FreqVal`);
      if (freqEl && !freqEl.querySelector("input.inline-val-editor")) {
        freqEl.textContent = f >= 1000 ? `${(f / 1000).toFixed(1)}k` : `${Math.round(f)}Hz`;
      }
      if (bandKey === "Low") updateKnobAngle(`mic${ch}LowFreqCap`, f, 60, 400);
      if (bandKey === "Mid") updateKnobAngle(`mic${ch}MidFreqCap`, f, 300, 5000);
      if (bandKey === "High") updateKnobAngle(`mic${ch}HighFreqCap`, f, 2500, 16000);

      const qEl = el(`mic${ch}${bandKey}QVal`);
      if (qEl && !qEl.querySelector("input.inline-val-editor")) {
        qEl.textContent = q.toFixed(1);
      }
      const maxQ = bandKey === "Mid" ? 8.0 : 6.0;
      updateKnobAngle(`mic${ch}${bandKey}QCap`, q, 0.5, maxQ);
    });
  }

  async function populateMicDevices() {
    if (!navigator.mediaDevices?.enumerateDevices) return;
    try {
      const devices = await navigator.mediaDevices.enumerateDevices();
      const audioInputs = devices.filter((d) => d.kind === "audioinput");

      [1, 2].forEach((ch) => {
        const sel = el(`mic${ch}DeviceSelect`);
        if (!sel) return;
        const prev = sel.value;
        sel.innerHTML = `<option value="">-- Off / Pilih Mic ${ch} --</option>`;
        audioInputs.forEach((d, idx) => {
          const opt = document.createElement("option");
          opt.value = d.deviceId;
          opt.textContent = d.label || `Mic / Line Input ${idx + 1}`;
          sel.appendChild(opt);
        });
        if (prev && [...sel.options].some((o) => o.value === prev)) {
          sel.value = prev;
        }
      });
    } catch (_) {}
  }

  async function connectMonoMicChannel(ch) {
    await ensureAudioEngine();
    const st = micState[ch];
    const devSel = el(`mic${ch}DeviceSelect`);
    const chSel = el(`mic${ch}ChannelSelect`);
    const btn = el(`mic${ch}ActiveBtn`);
    const deviceId = devSel?.value || "";

    if (st.stream) {
      st.stream.getTracks().forEach((t) => t.stop());
      st.stream = null;
    }
    if (st.source) {
      try {
        st.source.disconnect();
      } catch (_) {}
      st.source = null;
    }
    if (st.monoMerger) {
      try {
        st.monoMerger.disconnect();
      } catch (_) {}
      st.monoMerger = null;
    }

    if (!deviceId) {
      st.active = false;
      if (btn) {
        btn.classList.remove("active-green");
        btn.innerHTML = `<span class="btn-led"></span>Mic ${ch} OFF`;
      }
      sendMicToHost(ch);
      return;
    }

    if (isJuceHost()) {
      st.active = true;
      if (btn) {
        btn.classList.add("active-green");
        btn.innerHTML = `<span class="btn-led"></span>Mic ${ch} ON`;
      }
      sendMicToHost(ch);
      return;
    }

    try {
      st.stream = await navigator.mediaDevices.getUserMedia({
        audio: {
          deviceId: { exact: deviceId },
          echoCancellation: false,
          noiseSuppression: false,
          autoGainControl: false,
          googEchoCancellation: false,
          googNoiseSuppression: false,
          googAutoGainControl: false,
          googHighpassFilter: false,
          channelCount: 2,
          sampleRate: 48000,
          latency: 0.005,
        },
      });

      await populateMicDevices();
      if (devSel) devSel.value = deviceId;

      st.source = audioCtx.createMediaStreamSource(st.stream);
      st.splitter = audioCtx.createChannelSplitter(2);
      st.preampGain = audioCtx.createGain();
      st.hpfNode = audioCtx.createBiquadFilter();
      st.hpfNode.type = "highpass";
      st.hpfNode.Q.value = 0.707;

      st.lowNode = audioCtx.createBiquadFilter();
      st.lowNode.type = "peaking";
      st.midNode = audioCtx.createBiquadFilter();
      st.midNode.type = "peaking";
      st.highNode = audioCtx.createBiquadFilter();
      st.highNode.type = "peaking";

      st.monoMerger = audioCtx.createChannelMerger(2);

      st.source.connect(st.splitter);
      const mode = chSel?.value || (ch === 1 ? "0" : "1");
      if (mode === "0") {
        st.splitter.connect(st.preampGain, 0);
      } else if (mode === "1") {
        st.splitter.connect(st.preampGain, 1);
      } else {
        st.splitter.connect(st.preampGain, 0);
        st.splitter.connect(st.preampGain, 1);
      }

      st.preampGain.connect(st.hpfNode);
      st.hpfNode.connect(st.lowNode);
      st.lowNode.connect(st.midNode);
      st.midNode.connect(st.highNode);

      st.fxOut = micFxNodes[ch].out || audioCtx.createGain();
      micFxNodes[ch].out = st.fxOut;
      wireMicFxChain(ch, st.highNode, st.fxOut);
      st.fxOut.connect(st.monoMerger, 0, 0);
      st.fxOut.connect(st.monoMerger, 0, 1);

      st.monoMerger.connect(micSumNode);

      st.active = true;
      updateMicPreampGain(ch);
      updateMicParametricDSP(ch);
      sendMicToHost(ch);

      if (btn) {
        btn.classList.add("active-green");
        btn.innerHTML = `<span class="btn-led"></span>Mic ${ch} ON`;
      }
    } catch (err) {
      st.active = false;
      if (el("routingStatus")) {
        el("routingStatus").textContent = `MIC ${ch} ERR: ${err.message}`;
      }
    }
  }

  [1, 2].forEach((ch) => {
    const st = micState[ch];
    const devSel = el(`mic${ch}DeviceSelect`);
    const chSel = el(`mic${ch}ChannelSelect`);
    const padBtn = el(`mic${ch}PadBtn`);
    const phantomBtn = el(`mic${ch}PhantomBtn`);
    const activeBtn = el(`mic${ch}ActiveBtn`);

    if (devSel) devSel.onchange = () => connectMonoMicChannel(ch);
    if (chSel)
      chSel.onchange = () => {
        if (st.active) connectMonoMicChannel(ch);
        else sendMicToHost(ch);
      };

    const setMicGain = (v) => {
      st.gainDb = clamp(Number(v.toFixed(1)), -24, 24);
      updateMicPreampGain(ch);
      sendMicToHost(ch);
    };
    bindRotaryKnob(`mic${ch}GainKnob`, () => st.gainDb, setMicGain, -24, 24, 0.5, 0);
    makeValueEditable(`mic${ch}GainVal`, () => st.gainDb, setMicGain);

    if (padBtn) {
      padBtn.onclick = () => {
        st.pad = !st.pad;
        padBtn.classList.toggle("active-amber", st.pad);
        updateMicPreampGain(ch);
        sendMicToHost(ch);
      };
    }

    if (phantomBtn) {
      phantomBtn.onclick = () => {
        st.phantom = !st.phantom;
        phantomBtn.classList.toggle("active-red", st.phantom);
        if (el("routingStatus")) {
          el("routingStatus").textContent = st.phantom
            ? `MIC ${ch}: PASTIKAN TOMBOL +48V HARDWARE STUDIO 4 PRO OTG AKTIF`
            : `MIC ${ch}: +48V INDICATOR OFF`;
        }
      };
    }

    if (activeBtn) {
      activeBtn.onclick = async () => {
        if (!st.active) {
          await connectMonoMicChannel(ch);
        } else {
          st.active = false;
          updateMicPreampGain(ch);
          activeBtn.classList.remove("active-green");
          activeBtn.innerHTML = `<span class="btn-led"></span>Mic ${ch} MUTE`;
          sendMicToHost(ch);
        }
      };
    }

    const setMicHpf = (v) => {
      st.hpfFreq = clamp(Math.round(v), 20, 300);
      syncMicPotentiometersUI(ch);
      updateMicParametricDSP(ch);
    };
    bindRotaryKnob(`mic${ch}HpfKnob`, () => st.hpfFreq, setMicHpf, 20, 300, 1, 80);
    makeValueEditable(`mic${ch}HpfVal`, () => st.hpfFreq, setMicHpf);

    ["Low", "Mid", "High"].forEach((bandKey) => {
      const lower = bandKey.toLowerCase();
      const faderEl = el(`mic${ch}${bandKey}GainFader`);
      const setBandGain = (v) => {
        st[`${lower}Gain`] = clamp(Number(v.toFixed(1)), -15, 15);
        syncMicPotentiometersUI(ch);
        updateMicParametricDSP(ch);
      };

      if (faderEl) {
        faderEl.addEventListener("input", (e) => {
          setBandGain(parseFloat(e.target.value));
        });
        faderEl.addEventListener("dblclick", () => {
          setBandGain(0);
        });
      }

      makeValueEditable(`mic${ch}${bandKey}GainVal`, () => st[`${lower}Gain`], setBandGain);
    });

    const setLowFreq = (v) => {
      st.lowFreq = clamp(Math.round(v), 60, 400);
      syncMicPotentiometersUI(ch);
      updateMicParametricDSP(ch);
    };
    bindRotaryKnob(`mic${ch}LowFreqKnob`, () => st.lowFreq, setLowFreq, 60, 400, 5, 120);
    makeValueEditable(`mic${ch}LowFreqVal`, () => st.lowFreq, setLowFreq, { mini: true });

    const setLowQ = (v) => {
      st.lowQ = clamp(Number(v.toFixed(1)), 0.5, 6.0);
      syncMicPotentiometersUI(ch);
      updateMicParametricDSP(ch);
    };
    bindRotaryKnob(`mic${ch}LowQKnob`, () => st.lowQ, setLowQ, 0.5, 6.0, 0.1, 1.2);
    makeValueEditable(`mic${ch}LowQVal`, () => st.lowQ, setLowQ, { mini: true });

    const setMidFreq = (v) => {
      st.midFreq = clamp(Math.round(v), 300, 5000);
      syncMicPotentiometersUI(ch);
      updateMicParametricDSP(ch);
    };
    bindRotaryKnob(`mic${ch}MidFreqKnob`, () => st.midFreq, setMidFreq, 300, 5000, 20, 1200);
    makeValueEditable(`mic${ch}MidFreqVal`, () => st.midFreq, setMidFreq, { mini: true });

    const setMidQ = (v) => {
      st.midQ = clamp(Number(v.toFixed(1)), 0.5, 8.0);
      syncMicPotentiometersUI(ch);
      updateMicParametricDSP(ch);
    };
    bindRotaryKnob(`mic${ch}MidQKnob`, () => st.midQ, setMidQ, 0.5, 8.0, 0.1, 1.8);
    makeValueEditable(`mic${ch}MidQVal`, () => st.midQ, setMidQ, { mini: true });

    const setHighFreq = (v) => {
      st.highFreq = clamp(Math.round(v), 2500, 16000);
      syncMicPotentiometersUI(ch);
      updateMicParametricDSP(ch);
    };
    bindRotaryKnob(`mic${ch}HighFreqKnob`, () => st.highFreq, setHighFreq, 2500, 16000, 100, 6500);
    makeValueEditable(`mic${ch}HighFreqVal`, () => st.highFreq, setHighFreq, { mini: true });

    const setHighQ = (v) => {
      st.highQ = clamp(Number(v.toFixed(1)), 0.5, 6.0);
      syncMicPotentiometersUI(ch);
      updateMicParametricDSP(ch);
    };
    bindRotaryKnob(`mic${ch}HighQKnob`, () => st.highQ, setHighQ, 0.5, 6.0, 0.1, 1.0);
    makeValueEditable(`mic${ch}HighQVal`, () => st.highQ, setHighQ, { mini: true });

    const peqOnBtn = el(`mic${ch}PeqOnBtn`);
    if (peqOnBtn) {
      peqOnBtn.onclick = () => {
        st.peqEnabled = !st.peqEnabled;
        peqOnBtn.classList.toggle("active-amber", st.peqEnabled);
        peqOnBtn.innerHTML = `<span class="btn-led"></span>${
          st.peqEnabled ? "EQ ON" : "EQ BYP"
        }`;
        updateMicParametricDSP(ch);
      };
    }

    const peqFlatBtn = el(`mic${ch}PeqFlatBtn`);
    if (peqFlatBtn) {
      peqFlatBtn.onclick = () => {
        st.hpfFreq = 80;
        st.lowGain = 0;
        st.lowFreq = 120;
        st.lowQ = 1.2;
        st.midGain = 0;
        st.midFreq = 1200;
        st.midQ = 1.8;
        st.highGain = 0;
        st.highFreq = 6500;
        st.highQ = 1.0;
        syncMicPotentiometersUI(ch);
        updateMicParametricDSP(ch);
      };
    }

    syncMicPotentiometersUI(ch);
  });

  // Main Button Event Bindings
  if (el("logoLedModeBtn")) {
    el("logoLedModeBtn").onclick = (e) => {
      e.stopPropagation();
      logoLedMode = (logoLedMode + 1) % LOGO_LED_MODES.length;
      e.currentTarget.textContent = LOGO_LED_MODES[logoLedMode];
      updateLogoRhythmLeds(lastOutDb);
    };
  }

  if (el("rtaModeBtn")) {
    el("rtaModeBtn").onclick = (e) => {
      e.stopPropagation();
      rtaModeIndex = (rtaModeIndex + 1) % RTA_MODES.length;
      e.currentTarget.textContent = RTA_LABELS[rtaModeIndex];
      drawEqAndRta();
    };
  }

  if (el("engineBtn")) {
    el("engineBtn").onclick = async () => {
      await ensureAudioEngine();
      updateFinalMasterDsp();
      await updateOutputRouting();
    };
  }

  if (el("captureTabBtn")) {
    el("captureTabBtn").onclick = async () => {
      if (el("inputSelect")) el("inputSelect").value = "browser-audio";
      await connectInputSource();
    };
  }

  if (el("refreshDevicesBtn")) {
    el("refreshDevicesBtn").onclick = async () => {
      await refreshAudioDevices(false);
      await populateMicDevices();
    };
  }

  if (el("testToneBtn")) {
    el("testToneBtn").onclick = async (e) => {
      if (isJuceHost()) {
        testRunning = !testRunning;
        e.currentTarget.classList.toggle("active-amber", testRunning);
        postToHost({ type: "testTone", active: testRunning });
        return;
      }

      await ensureAudioEngine();
      if (!testRunning) {
        testOsc = audioCtx.createOscillator();
        testGain = audioCtx.createGain();
        testOsc.type = "sine";
        testOsc.frequency.value = 1000;
        testGain.gain.value = 0.08;
        testOsc.connect(testGain);
        testGain.connect(preGainNode);
        testOsc.start();
        testRunning = true;
        e.currentTarget.classList.add("active-amber");
      } else {
        try {
          testOsc?.stop();
          testOsc?.disconnect();
          testGain?.disconnect();
        } catch (_) {}
        testOsc = null;
        testGain = null;
        testRunning = false;
        e.currentTarget.classList.remove("active-amber");
      }
    };
  }

  if (el("inputSelect")) el("inputSelect").onchange = async () => await connectInputSource();
  if (el("outputSelect")) el("outputSelect").onchange = async () => await updateOutputRouting();
  if (el("outChannelMode")) el("outChannelMode").onchange = () => applyOutputChannelMode();

  if (el("finalMasterMuteBtn")) {
    el("finalMasterMuteBtn").onclick = (e) => {
      finalMasterMuted = !finalMasterMuted;
      e.currentTarget.classList.toggle("active-red", finalMasterMuted);
      e.currentTarget.innerHTML = `<span class="btn-led"></span>${
        finalMasterMuted ? "MASTER MUTED" : "Master Mute"
      }`;
      syncFinalMasterLabel();
      updateFinalMasterDsp();
      sendMasterToHost();
    };
  }

  if (el("subBoostBypassBtn")) {
    el("subBoostBypassBtn").onclick = (e) => {
      subBoostOn = !subBoostOn;
      e.currentTarget.classList.toggle("active-amber", subBoostOn);
      e.currentTarget.innerHTML = `<span class="btn-led"></span>${
        subBoostOn ? "Sub Boost ON" : "Sub BYPASS"
      }`;
      applyAllFiltersToDSP();
      drawEqAndRta();
    };
  }

  if (el("subPhaseInvBtn")) {
    el("subPhaseInvBtn").onclick = (e) => {
      subPhaseInverted = !subPhaseInverted;
      e.currentTarget.classList.toggle("active-red", subPhaseInverted);
      applyAllFiltersToDSP();
    };
  }

  if (el("masterPeqBypassBtn")) {
    el("masterPeqBypassBtn").onclick = (e) => {
      masterPeqOn = !masterPeqOn;
      e.currentTarget.classList.toggle("active-amber", masterPeqOn);
      e.currentTarget.innerHTML = `<span class="btn-led"></span>${
        masterPeqOn ? "Prametrix ON" : "Prametrix BYP"
      }`;
      applyAllFiltersToDSP();
      drawEqAndRta();
    };
  }

  if (el("masterPeqFlatBtn")) {
    el("masterPeqFlatBtn").onclick = () => {
      masterPeqBands.forEach((b) => {
        b.gain = 0;
      });
      syncSubAndMasterPeqUI();
      applyAllFiltersToDSP();
      drawEqAndRta();
    };
  }

  if (el("gateBypassBtn")) {
    el("gateBypassBtn").onclick = (e) => {
      gateEnabled = !gateEnabled;
      e.currentTarget.classList.toggle("active-green", gateEnabled);
      e.currentTarget.innerHTML = `<span class="btn-led"></span>${
        gateEnabled ? "Gate ON" : "Gate OFF"
      }`;
    };
  }

  if (el("compBypassBtn")) {
    el("compBypassBtn").onclick = (e) => {
      compEnabled = !compEnabled;
      e.currentTarget.classList.toggle("active-amber", compEnabled);
      e.currentTarget.innerHTML = `<span class="btn-led"></span>${
        compEnabled ? "Comp ON" : "Comp OFF"
      }`;
      applyAllFiltersToDSP();
    };
  }

  if (el("limiterBtn")) {
    el("limiterBtn").onclick = (e) => {
      limiterEnabled = !limiterEnabled;
      e.currentTarget.classList.toggle("active-amber", limiterEnabled);
      applyAllFiltersToDSP();
    };
  }

  if (el("phaseBtn")) {
    el("phaseBtn").onclick = (e) => {
      phaseInverted = !phaseInverted;
      e.currentTarget.classList.toggle("active-amber", phaseInverted);
      applyAllFiltersToDSP();
    };
  }

  if (el("fbqBtn")) {
    el("fbqBtn").onclick = (e) => {
      fbqEnabled = !fbqEnabled;
      e.currentTarget.classList.toggle("active-red", fbqEnabled);
      if (!fbqEnabled) {
        document
          .querySelectorAll(".fader-strip")
          .forEach((s) => s.classList.remove("fbq-hot"));
      }
    };
  }

  if (el("rangeBtn")) {
    el("rangeBtn").onclick = (e) => {
      eqRange = eqRange === 12 ? 6 : 12;
      e.currentTarget.classList.toggle("active-amber", eqRange === 6);
      bands.forEach((b) => {
        b.gain = clamp(b.gain, -eqRange, eqRange);
      });
      syncAllUI();
      applyAllFiltersToDSP();
    };
  }

  if (el("rtaBtn")) {
    el("rtaBtn").onclick = (e) => {
      rtaEnabled = !rtaEnabled;
      e.currentTarget.classList.toggle("active-green", rtaEnabled);
    };
  }

  if (el("peakHoldBtn")) {
    el("peakHoldBtn").onclick = (e) => {
      peakHoldEnabled = !peakHoldEnabled;
      e.currentTarget.classList.toggle("active-green", peakHoldEnabled);
      if (!peakHoldEnabled) peakHoldBins.fill(-100);
    };
  }

  if (el("abBtn")) {
    el("abBtn").onclick = (e) => {
      if (activeSlot === "A") {
        slotABands = JSON.parse(JSON.stringify(bands));
        bands = JSON.parse(JSON.stringify(slotBBands));
        activeSlot = "B";
      } else {
        slotBBands = JSON.parse(JSON.stringify(bands));
        bands = JSON.parse(JSON.stringify(slotABands));
        activeSlot = "A";
      }
      e.currentTarget.classList.toggle("active-amber", activeSlot === "B");
      syncAllUI();
      applyAllFiltersToDSP();
    };
  }

  if (el("globalBypassBtn")) {
    el("globalBypassBtn").onclick = (e) => {
      eqBypassed = !eqBypassed;
      e.currentTarget.classList.toggle("active-amber", !eqBypassed);
      e.currentTarget.innerHTML = `<span class="btn-led"></span>${
        eqBypassed ? "EQ BYPASS" : "EQ Active"
      }`;
      applyAllFiltersToDSP();
      drawEqAndRta();
    };
  }

  if (el("resetEqBtn")) {
    el("resetEqBtn").onclick = () => {
      bands = createDefaultBands();
      syncAllUI();
      applyAllFiltersToDSP();
      bands.forEach((b, idx) => {
        postToHost({ type: "bandGain", band: idx, gain: 0 });
        postToHost({ type: "bandQ", band: idx, q: b.q });
        postToHost({ type: "bandMute", band: idx, muted: false });
      });
    };
  }

  if (el("presetSelect")) el("presetSelect").onchange = (e) => applyPreset(e.target.value);

  if (el("savePresetBtn")) {
    el("savePresetBtn").onclick = () => {
      const nameInput = el("customPresetName");
      const name = nameInput ? nameInput.value.trim() : "";
      if (!name) return;
      const saved = getAllSavedPresets();
      saved[name] = {
        bands: JSON.parse(JSON.stringify(bands)),
        hpf: hpfFreq,
        lpf: lpfFreq,
        sub: {
          on: subBoostOn,
          phaseInv: subPhaseInverted,
          freq: subFreq,
          boost: subBoostDb,
          lpf: subLpfFreq,
          punch: subPunchDb,
        },
        masterPeq: JSON.parse(JSON.stringify(masterPeqBands)),
      };
      localStorage.setItem(STORAGE_KEY, JSON.stringify(saved));
      if (nameInput) nameInput.value = "";
      loadCustomPresetsDropdown();
      if (el("presetSelect")) el("presetSelect").value = `custom:${name}`;
    };
  }

  navigator.mediaDevices?.addEventListener("devicechange", () => {
    refreshAudioDevices(false);
    populateMicDevices();
  });

  function bindHostTelemetry() {
    if (window.__JUCE__?.backend?.addEventListener) {
      window.__JUCE__.backend.addEventListener("cawetTelemetry", (data) => {
        if (!data) return;
        if (typeof data.inDb === "number") updateLedBar("inLedSegments", data.inDb);
        if (typeof data.outDb === "number") {
          lastOutDb = data.outDb;
          updateLedBar("outLedSegments", data.outDb);
          updateLogoRhythmLeds(data.outDb);
        }
        if (typeof data.inDb === "number" && typeof data.outDb === "number" && el("dbReadout")) {
          const inStr = data.inDb <= -95 ? "-inf" : data.inDb.toFixed(1);
          const outStr = data.outDb <= -95 ? "-inf" : data.outDb.toFixed(1);
          el("dbReadout").textContent = `IN: ${inStr} dB | OUT: ${outStr} dB`;
        }
        if (typeof data.sampleRate === "number" && el("srBadge")) {
          el("srBadge").textContent = `${(data.sampleRate / 1000).toFixed(1)} kHz`;
        }
      });
    }
    postToHost({ type: "ready" });
  }

  function initApp() {
    buildLedMeters();
    build32FaderUI();
    initAllKnobs();
    loadCustomPresetsDropdown();
    selectBand(15);
    drawEqAndRta();
    refreshAudioDevices(false);
    populateMicDevices();

    [1, 2].forEach((ch) => {
      const s = micFxState[ch];
      if (el(`mic${ch}FxBypassBtn`)) {
        el(`mic${ch}FxBypassBtn`).onclick = () => {
          s.fxOn = !s.fxOn;
          syncMicFxUI(ch);
          applyMicFxDSP(ch);
        };
      }
      if (el(`mic${ch}GateOnBtn`)) {
        el(`mic${ch}GateOnBtn`).onclick = () => {
          s.gateOn = !s.gateOn;
          syncMicFxUI(ch);
          applyMicFxDSP(ch);
        };
      }
      if (el(`mic${ch}CompOnBtn`)) {
        el(`mic${ch}CompOnBtn`).onclick = () => {
          s.compOn = !s.compOn;
          syncMicFxUI(ch);
          applyMicFxDSP(ch);
        };
      }
      if (el(`mic${ch}RevOnBtn`)) {
        el(`mic${ch}RevOnBtn`).onclick = () => {
          s.revOn = !s.revOn;
          syncMicFxUI(ch);
          applyMicFxDSP(ch);
        };
      }
      bindRotaryKnob(`mic${ch}GateKnob`, () => s.gateThresh, (v) => { s.gateThresh = v; syncMicFxUI(ch); }, -80, -20, 1, -55);
      bindRotaryKnob(`mic${ch}CompKnob`, () => s.compRatio, (v) => { s.compRatio = v; syncMicFxUI(ch); applyMicFxDSP(ch); }, 1, 12, 0.2, 3.0);
      bindRotaryKnob(`mic${ch}RevKnob`, () => s.revMix, (v) => { s.revMix = v; syncMicFxUI(ch); applyMicFxDSP(ch); }, 0, 0.75, 0.02, 0.15);
      syncMicFxUI(ch);
    });

    bindHostTelemetry();
const editMarqueeBtn = el("editSubMarqueeBtn");
const marqueeRow = el("subMarqueeEditorRow");
const marqueeInput = el("subMarqueeInput");
const saveMarqueeBtn = el("saveSubMarqueeBtn");
const marqueeText = el("subMarqueeText");

if (editMarqueeBtn && marqueeRow && marqueeInput && marqueeText) {
  editMarqueeBtn.onclick = () => {
    const isOpen = marqueeRow.style.display === "flex";
    marqueeRow.style.display = isOpen ? "none" : "flex";
    if (!isOpen) {
      marqueeInput.value = marqueeText.textContent.trim();
      marqueeInput.focus();
    }
  };
}

if (saveMarqueeBtn && marqueeRow && marqueeInput && marqueeText) {
  saveMarqueeBtn.onclick = () => {
    const val = marqueeInput.value.trim();
    if (val) marqueeText.textContent = val;
    marqueeRow.style.display = "none";
  };
}
    requestAnimationFrame(processMeterAndGate);
  }

  if (document.readyState === "loading") {
    document.addEventListener("DOMContentLoaded", initApp);
  } else {
    initApp();
  }
})();

const rackConfigs = [
  { btnId: "toggleEq32RackBtn", rackId: "eq32Rack", label: "EQ 32-BAND" },
  { btnId: "toggleSubRackBtn", rackId: "subRack", label: "PARAMETRIX" },
  { btnId: "toggleMicRackBtn", rackId: "micPreampRack", label: "MIC" },
];

let activeRackId = "eq32Rack";

function renderActiveRack() {
  rackConfigs.forEach(({ btnId, rackId, label }) => {
    const btn = document.getElementById(btnId);
    const rack = document.getElementById(rackId);
    const isOpen = rackId === activeRackId;
    if (rack) {
      rack.style.display = isOpen ? "block" : "none";
    }
    if (btn) {
      btn.textContent = label;
      btn.classList.toggle("active-amber", isOpen);
    }
  });
}

document.addEventListener("click", (e) => {
  const btn = e.target.closest(
    "#toggleEq32RackBtn, #toggleSubRackBtn, #toggleMicRackBtn"
  );
  if (!btn) return;
  const cfg = rackConfigs.find((item) => item.btnId === btn.id);
  if (!cfg) return;
  activeRackId = cfg.rackId;
  renderActiveRack();
});

if (document.readyState === "loading") {
  document.addEventListener("DOMContentLoaded", renderActiveRack);
} else {
  renderActiveRack();
}
