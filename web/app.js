(() => {
  let currentCycleDate = todayIso();
  let chartView = "week"; // "day" | "week" | "month"
  let chartAnchorDate = todayIso();
  let lastKnownToday = todayIso();
  let goalConfig = {
    mode: "fixed_cycle",
    cycle_start_date: todayIso(),
    cycle_days: 14,
    target_km: 28.0,
  };
  let dailyChart = null;

  const WEEKDAYS_VI = [
    "Chủ Nhật",
    "Thứ Hai",
    "Thứ Ba",
    "Thứ Tư",
    "Thứ Năm",
    "Thứ Sáu",
    "Thứ Bảy",
  ];

  const $ = (id) => document.getElementById(id);

  function todayIso() {
    const d = new Date();
    const y = d.getFullYear();
    const m = String(d.getMonth() + 1).padStart(2, "0");
    const day = String(d.getDate()).padStart(2, "0");
    return `${y}-${m}-${day}`;
  }

  // Convert YYYY-MM-DD -> DD/MM/YYYY
  function formatDmy(iso) {
    if (!iso || typeof iso !== "string" || iso.length < 10) return iso || "--/--/----";
    const [y, m, d] = iso.slice(0, 10).split("-");
    return `${d}/${m}/${y}`;
  }

  // Convert YYYY-MM-DD -> DD/MM (for chart X-axis)
  function formatDm(iso) {
    if (!iso || typeof iso !== "string" || iso.length < 10) return iso || "";
    const [, m, d] = iso.slice(0, 10).split("-");
    return `${d}/${m}`;
  }

  // Convert YYYY-MM-DDTHH:MM:SS -> DD/MM/YYYY HH:MM:SS
  function formatDateTimeVi(isoTs) {
    if (!isoTs) return "--";
    const datePart = formatDmy(isoTs.slice(0, 10));
    const timePart = isoTs.length >= 19 ? isoTs.slice(11, 19) : "";
    return timePart ? `${datePart} ${timePart}` : datePart;
  }

  function shiftIsoDate(iso, deltaDays) {
    const [y, m, d] = iso.split("-").map(Number);
    const dt = new Date(Date.UTC(y, m - 1, d + deltaDays));
    const yy = dt.getUTCFullYear();
    const mm = String(dt.getUTCMonth() + 1).padStart(2, "0");
    const dd = String(dt.getUTCDate()).padStart(2, "0");
    return `${yy}-${mm}-${dd}`;
  }

  function syncDateMaxLimits() {
    const maxToday = todayIso();
    if ($("manual-date")) $("manual-date").max = maxToday;
    if ($("confirm-date")) $("confirm-date").max = maxToday;
  }

  function tickRealtimeClock() {
    const now = new Date();
    const weekday = WEEKDAYS_VI[now.getDay()];
    const dd = String(now.getDate()).padStart(2, "0");
    const mm = String(now.getMonth() + 1).padStart(2, "0");
    const yyyy = now.getFullYear();
    const hh = String(now.getHours()).padStart(2, "0");
    const mi = String(now.getMinutes()).padStart(2, "0");
    const ss = String(now.getSeconds()).padStart(2, "0");
    $("realtime-text").textContent = `${weekday}, ${dd}/${mm}/${yyyy} · ${hh}:${mi}:${ss}`;

    // Automatically advance dashboard if midnight passes while tab stays open
    const nowIso = todayIso();
    if (nowIso !== lastKnownToday) {
      const wasViewingToday = currentCycleDate === lastKnownToday;
      const wasChartToday = chartAnchorDate === lastKnownToday;
      lastKnownToday = nowIso;
      syncDateMaxLimits();
      if (wasViewingToday) {
        currentCycleDate = nowIso;
      }
      if (wasChartToday) {
        chartAnchorDate = nowIso;
      }
      refreshAll();
    }
  }

  function updateDmyHints() {
    $("cfg-start-dmy").textContent = $("cfg-start-date").value
      ? `(${formatDmy($("cfg-start-date").value)})`
      : "";
    $("manual-date-dmy").textContent = $("manual-date").value
      ? `(${formatDmy($("manual-date").value)})`
      : "";
    $("confirm-date-dmy").textContent = $("confirm-date").value
      ? `(${formatDmy($("confirm-date").value)})`
      : "";
  }

  function updateSettingsPacePreview() {
    const days = Math.max(1, parseInt($("cfg-days").value || "1", 10));
    const km = Math.max(0, parseFloat($("cfg-target-km").value || "0"));
    const pace = km / days;
    $("cfg-pace-preview").innerHTML =
      `Trung bình chỉ tiêu: <strong>${pace.toFixed(2)} km/ngày</strong> (${days} ngày · ${km.toFixed(1)} km)`;

    const isRolling = $("cfg-mode").value === "rolling";
    $("cfg-start-date").disabled = isRolling;
    $("btn-set-start-today").disabled = isRolling;
    $("cfg-start-wrap").style.opacity = isRolling ? "0.5" : "1";
    updateDmyHints();
  }

  function showFeedback(message, type = "info") {
    const el = $("feedback-banner");
    el.textContent = message;
    el.className = `notice notice-${type}`;
  }

  function clearFeedback() {
    $("feedback-banner").className = "notice hidden";
  }

  async function apiFetch(path, options = {}) {
    const resp = await fetch(path, options);
    const data = await resp.json().catch(() => ({}));
    if (!resp.ok) {
      throw new Error(data.error || `HTTP ${resp.status}`);
    }
    return data;
  }

  function populateSettingsForm(cfg) {
    goalConfig = { ...goalConfig, ...cfg };
    $("cfg-mode").value = goalConfig.mode || "fixed_cycle";
    $("cfg-start-date").value = goalConfig.cycle_start_date || todayIso();
    $("cfg-days").value = goalConfig.cycle_days;
    $("cfg-target-km").value = goalConfig.target_km;
    updateSettingsPacePreview();
  }

  function renderStats(stats) {
    const dailyGoal = stats.target_km / stats.cycle_days;
    const modeLabel =
      stats.mode === "rolling"
        ? `Cửa sổ trượt ${stats.cycle_days} ngày gần nhất`
        : `Chu kỳ ${stats.cycle_days} ngày (mốc ${formatDmy(stats.anchor_date)})`;

    $("goal-subtitle").textContent =
      `${modeLabel} · Mục tiêu ${Number(stats.target_km).toFixed(1)} km (${dailyGoal.toFixed(2)} km/ngày)`;

    $("cycle-range").textContent = `${formatDmy(stats.cycle_start)} → ${formatDmy(stats.cycle_end)}`;
    $("stat-total-km").textContent = stats.total_km.toFixed(2);
    $("stat-target-km").textContent = Number.isInteger(stats.target_km)
      ? stats.target_km.toFixed(0)
      : stats.target_km.toFixed(1);

    const pct = Math.min(100, Math.max(0, stats.progress_percent));
    $("stat-progress-bar").style.width = `${pct.toFixed(1)}%`;
    $("stat-progress-text").textContent = `${stats.progress_percent.toFixed(1)}% hoàn thành`;

    const deltaEl = $("stat-delta");
    const sign = stats.delta_km >= 0 ? "+" : "";
    deltaEl.textContent = `${sign}${stats.delta_km.toFixed(2)} km`;
    deltaEl.className = `kpi-value ${stats.delta_km >= 0 ? "delta-ahead" : "delta-behind"}`;
    $("stat-expected").textContent =
      `Chỉ tiêu tính tới hiện tại (${stats.days_passed} ngày): ${stats.expected_km_so_far.toFixed(2)} km`;

    $("stat-pace").innerHTML = `${stats.required_daily_pace.toFixed(2)} <small>km/ngày</small>`;
    $("stat-days").textContent =
      `Đã qua ${stats.days_passed}/${stats.cycle_days} ngày · Còn ${stats.days_left} ngày`;

    const badge = $("stat-status-badge");
    if (stats.is_completed) {
      badge.textContent = "Đã hoàn thành 🎉";
      badge.className = "status-pill status-done";
    } else if (stats.days_passed === 0) {
      badge.textContent = "Chưa bắt đầu";
      badge.className = "status-pill status-pending";
    } else {
      badge.textContent = stats.delta_km >= 0 ? "Đúng / Vượt tiến độ" : "Cần chạy bù";
      badge.className = "status-pill status-pending";
    }
    $("stat-ref-date").textContent = `Tính theo ngày thực: ${formatDmy(stats.reference_date)}`;
  }

  function getMondayIso(iso) {
    const [y, m, d] = iso.split("-").map(Number);
    const dt = new Date(Date.UTC(y, m - 1, d));
    const dayOfWeek = dt.getUTCDay(); // 0=Sun..6=Sat
    const diffToMon = dayOfWeek === 0 ? -6 : 1 - dayOfWeek;
    dt.setUTCDate(dt.getUTCDate() + diffToMon);
    return dt.toISOString().slice(0, 10);
  }

  function shiftMonthIso(iso, deltaMonths) {
    const [y, m] = iso.split("-").map(Number);
    const dt = new Date(Date.UTC(y, m - 1 + deltaMonths, 1));
    return dt.toISOString().slice(0, 10);
  }

  function getMonthBounds(iso) {
    const [y, m] = iso.split("-").map(Number);
    const first = new Date(Date.UTC(y, m - 1, 1));
    const last = new Date(Date.UTC(y, m, 0));
    const startIso = first.toISOString().slice(0, 10);
    const endIso = last.toISOString().slice(0, 10);
    const firstWeekday = first.getUTCDay(); // 0=Sun..6=Sat
    const leadingBlanks = firstWeekday === 0 ? 6 : firstWeekday - 1;
    return {
      year: y,
      month: m,
      daysInMonth: last.getUTCDate(),
      startIso,
      endIso,
      leadingBlanks,
    };
  }

  function destroyBarChart() {
    if (dailyChart) {
      dailyChart.destroy();
      dailyChart = null;
    }
  }

  function renderHourlyChart(dateIso, runs, dailyGoal) {
    $("chart-canvas-wrap").classList.remove("hidden");
    $("month-calendar-wrap").classList.add("hidden");
    $("chart-period-label").textContent =
      dateIso === todayIso() ? `Hôm nay (${formatDmy(dateIso)})` : formatDmy(dateIso);

    const hours = new Array(24).fill(0);
    let dayTotal = 0;
    for (const r of runs) {
      dayTotal += Number(r.distance_km);
      let hr = 12;
      if (r.created_at && r.created_at.length >= 13) {
        const parsed = parseInt(r.created_at.slice(11, 13), 10);
        if (!Number.isNaN(parsed) && parsed >= 0 && parsed <= 23) hr = parsed;
      }
      hours[hr] += Number(r.distance_km);
    }

    const pct = dailyGoal > 0 ? (dayTotal / dailyGoal) * 100 : 0;
    $("chart-legend-note").textContent =
      `Phân bổ theo giờ lưu · Tổng ngày: ${dayTotal.toFixed(2)} / ${dailyGoal.toFixed(2)} km (${pct.toFixed(0)}%)`;

    const labels = hours.map((_, h) => `${String(h).padStart(2, "0")}h`);
    const values = hours.map((v) => Number(v.toFixed(2)));

    destroyBarChart();
    const ctx = $("dailyChart").getContext("2d");
    dailyChart = new Chart(ctx, {
      type: "bar",
      data: {
        labels,
        datasets: [
          {
            label: "Quãng đường theo giờ (km)",
            data: values,
            backgroundColor: values.map((v) =>
              v > 0 ? "rgba(56, 189, 248, 0.82)" : "rgba(148, 163, 184, 0.12)"
            ),
            borderRadius: 5,
            maxBarThickness: 22,
          },
        ],
      },
      options: {
        responsive: true,
        maintainAspectRatio: false,
        plugins: {
          legend: { labels: { color: "#cbd5e1" } },
          tooltip: {
            callbacks: {
              title: (items) => `${formatDmy(dateIso)} · ${items[0].label}`,
            },
          },
        },
        scales: {
          x: {
            ticks: { color: "#94a3b8", maxRotation: 0, autoSkip: true, maxTicksLimit: 12 },
            grid: { color: "rgba(148,163,184,0.08)" },
          },
          y: {
            beginAtZero: true,
            ticks: { color: "#94a3b8" },
            grid: { color: "rgba(148,163,184,0.12)" },
          },
        },
      },
    });
  }

  function renderWeekChart(mondayIso, runs, dailyGoal) {
    $("chart-canvas-wrap").classList.remove("hidden");
    $("month-calendar-wrap").classList.add("hidden");

    const sundayIso = shiftIsoDate(mondayIso, 6);
    $("chart-period-label").textContent = `${formatDm(mondayIso)} → ${formatDmy(sundayIso)}`;
    const realToday = todayIso();
    $("chart-legend-note").textContent =
      `Đường đứt nét = ${dailyGoal.toFixed(2)} km/ngày · Viền sáng = Hôm nay (${formatDm(realToday)})`;

    const dayMap = {};
    for (const r of runs) {
      dayMap[r.run_date] = (dayMap[r.run_date] || 0) + Number(r.distance_km);
    }

    const shortDays = ["T2", "T3", "T4", "T5", "T6", "T7", "CN"];
    const weekDates = [];
    const labels = [];
    const values = [];
    for (let i = 0; i < 7; i++) {
      const iso = shiftIsoDate(mondayIso, i);
      weekDates.push(iso);
      labels.push(iso === realToday ? `${shortDays[i]} ${formatDm(iso)} ★` : `${shortDays[i]} ${formatDm(iso)}`);
      values.push(Number((dayMap[iso] || 0).toFixed(2)));
    }

    const goalLine = labels.map(() => Number(dailyGoal.toFixed(2)));
    destroyBarChart();
    const ctx = $("dailyChart").getContext("2d");
    dailyChart = new Chart(ctx, {
      data: {
        labels,
        datasets: [
          {
            type: "bar",
            label: "Quãng đường (km)",
            data: values,
            backgroundColor: values.map((v) =>
              v >= dailyGoal ? "rgba(34, 197, 94, 0.8)" : "rgba(56, 189, 248, 0.78)"
            ),
            borderColor: weekDates.map((d) => (d === realToday ? "#f8fafc" : "transparent")),
            borderWidth: weekDates.map((d) => (d === realToday ? 2 : 0)),
            borderRadius: 6,
            maxBarThickness: 38,
          },
          {
            type: "line",
            label: `Mục tiêu (${dailyGoal.toFixed(2)} km/ngày)`,
            data: goalLine,
            borderColor: "#f59e0b",
            borderWidth: 2,
            borderDash: [6, 5],
            pointRadius: 0,
            fill: false,
          },
        ],
      },
      options: {
        responsive: true,
        maintainAspectRatio: false,
        plugins: {
          legend: { labels: { color: "#cbd5e1" } },
          tooltip: {
            callbacks: {
              title: (items) => {
                const iso = weekDates[items[0].dataIndex];
                return iso === realToday ? `${formatDmy(iso)} (Hôm nay)` : formatDmy(iso);
              },
            },
          },
        },
        scales: {
          x: {
            ticks: { color: "#94a3b8" },
            grid: { color: "rgba(148,163,184,0.08)" },
          },
          y: {
            beginAtZero: true,
            ticks: { color: "#94a3b8" },
            grid: { color: "rgba(148,163,184,0.12)" },
          },
        },
      },
    });
  }

  function buildProgressRingSvg(dayNum, pct) {
    const r = 18;
    const c = 2 * Math.PI * r;
    const pct1 = Math.min(100, Math.max(0, pct));
    const pct2 = pct > 100 ? Math.min(100, pct - 100) : 0;
    const pct3 = pct > 200 ? Math.min(100, pct - 200) : 0;

    const arc1 = (pct1 / 100) * c;
    const arc2 = (pct2 / 100) * c;
    const arc3 = (pct3 / 100) * c;

    return `
      <div class="ring-wrap">
        <svg class="ring-svg" viewBox="0 0 44 44">
          <circle cx="22" cy="22" r="${r}" fill="none" stroke="rgba(148, 163, 184, 0.16)" stroke-width="4" />
          ${
            pct1 > 0
              ? `<circle cx="22" cy="22" r="${r}" fill="none" stroke="#22c55e" stroke-width="4"
                   stroke-dasharray="${arc1.toFixed(2)} ${c.toFixed(2)}"
                   stroke-linecap="round" transform="rotate(-90 22 22)" />`
              : ""
          }
          ${
            pct2 > 0
              ? `<circle cx="22" cy="22" r="${r}" fill="none" stroke="#ef4444" stroke-width="4"
                   stroke-dasharray="${arc2.toFixed(2)} ${c.toFixed(2)}"
                   stroke-linecap="round" transform="rotate(-90 22 22)" />`
              : ""
          }
          ${
            pct3 > 0
              ? `<circle cx="22" cy="22" r="${r}" fill="none" stroke="#3b82f6" stroke-width="4"
                   stroke-dasharray="${arc3.toFixed(2)} ${c.toFixed(2)}"
                   stroke-linecap="round" transform="rotate(-90 22 22)" />`
              : ""
          }
        </svg>
        <span class="ring-day-num">${dayNum}</span>
      </div>`;
  }

  function renderMonthCalendar(anchorIso, runs, dailyGoal) {
    destroyBarChart();
    $("chart-canvas-wrap").classList.add("hidden");
    const container = $("month-calendar-wrap");
    container.classList.remove("hidden");

    const info = getMonthBounds(anchorIso);
    const mm = String(info.month).padStart(2, "0");
    $("chart-period-label").textContent = `Tháng ${mm}/${info.year}`;
    $("chart-legend-note").textContent =
      `Mục tiêu ngày: ${dailyGoal.toFixed(2)} km (100%) · Bấm vào ngày để xem chi tiết theo giờ`;

    const dayMap = {};
    for (const r of runs) {
      dayMap[r.run_date] = (dayMap[r.run_date] || 0) + Number(r.distance_km);
    }

    const realToday = todayIso();
    let cellsHtml = "";
    for (let b = 0; b < info.leadingBlanks; b++) {
      cellsHtml += '<div class="day-cell is-empty"></div>';
    }
    for (let day = 1; day <= info.daysInMonth; day++) {
      const dd = String(day).padStart(2, "0");
      const iso = `${info.year}-${mm}-${dd}`;
      const km = dayMap[iso] || 0;
      const pct = dailyGoal > 0 ? (km / dailyGoal) * 100 : 0;
      const isToday = iso === realToday;
      cellsHtml += `
        <button type="button" class="day-cell ${isToday ? "is-today" : ""}" data-day-iso="${iso}"
                title="${formatDmy(iso)}: ${km.toFixed(2)} km (${pct.toFixed(0)}%)">
          ${buildProgressRingSvg(day, pct)}
          <span class="ring-km ${km > 0 ? "has-km" : ""}">${km > 0 ? km.toFixed(1) + "k" : "—"}</span>
        </button>`;
    }

    container.innerHTML = `
      <div class="month-legend">
        <span class="legend-item"><span class="legend-swatch" style="background:rgba(148,163,184,0.3)"></span>Chưa đạt</span>
        <span class="legend-item"><span class="legend-swatch" style="background:#22c55e"></span>Đạt ≤100%</span>
        <span class="legend-item"><span class="legend-swatch" style="background:#ef4444"></span>Vượt &gt;100%</span>
        <span class="legend-item"><span class="legend-swatch" style="background:#3b82f6"></span>Vượt &gt;200%</span>
      </div>
      <div class="month-weekdays">
        <span>T2</span><span>T3</span><span>T4</span><span>T5</span><span>T6</span><span>T7</span><span>CN</span>
      </div>
      <div class="month-grid">${cellsHtml}</div>
    `;

    container.querySelectorAll("[data-day-iso]").forEach((btn) => {
      btn.addEventListener("click", () => {
        chartAnchorDate = btn.getAttribute("data-day-iso");
        setChartView("day");
      });
    });
  }

  function setChartView(view) {
    chartView = view;
    $("view-day").classList.toggle("active", view === "day");
    $("view-week").classList.toggle("active", view === "week");
    $("view-month").classList.toggle("active", view === "month");
    refreshChartView();
  }

  async function refreshChartView() {
    try {
      const dailyGoal = Number(goalConfig.target_km) / Math.max(1, Number(goalConfig.cycle_days));
      if (chartView === "day") {
        const resp = await apiFetch(
          `/api/runs?from=${encodeURIComponent(chartAnchorDate)}&to=${encodeURIComponent(chartAnchorDate)}`
        );
        renderHourlyChart(chartAnchorDate, resp.runs || [], dailyGoal);
      } else if (chartView === "week") {
        const monday = getMondayIso(chartAnchorDate);
        const sunday = shiftIsoDate(monday, 6);
        const resp = await apiFetch(
          `/api/runs?from=${encodeURIComponent(monday)}&to=${encodeURIComponent(sunday)}`
        );
        renderWeekChart(monday, resp.runs || [], dailyGoal);
      } else {
        const info = getMonthBounds(chartAnchorDate);
        const resp = await apiFetch(
          `/api/runs?from=${encodeURIComponent(info.startIso)}&to=${encodeURIComponent(info.endIso)}`
        );
        renderMonthCalendar(chartAnchorDate, resp.runs || [], dailyGoal);
      }
    } catch (err) {
      showFeedback(`Không thể tải biểu đồ: ${err.message}`, "error");
    }
  }

  function openEvidenceModal(run) {
    $("modal-title").textContent = `Bằng chứng buổi chạy #${run.id}`;
    $("modal-meta").textContent = `Ngày ${formatDmy(run.run_date)} · ${Number(run.distance_km).toFixed(2)} km`;
    $("modal-image").src = run.image_url;
    $("modal-hash").textContent = `SHA-256: ${run.image_hash || "--"}`;
    $("evidence-modal").classList.remove("hidden");
  }

  function closeEvidenceModal() {
    $("evidence-modal").classList.add("hidden");
    $("modal-image").src = "";
  }

  let routeModalMap = null;
  let routeModalLayer = null;

  function formatDurationMMSS(totalSec) {
    const s = Math.max(0, Math.round(Number(totalSec) || 0));
    const hrs = Math.floor(s / 3600);
    const mins = Math.floor((s % 3600) / 60);
    const secs = s % 60;
    if (hrs > 0) {
      return `${hrs}:${String(mins).padStart(2, "0")}:${String(secs).padStart(2, "0")}`;
    }
    return `${String(mins).padStart(2, "0")}:${String(secs).padStart(2, "0")}`;
  }

  function formatPace(secPerKm) {
    if (!secPerKm || !Number.isFinite(secPerKm) || secPerKm <= 0) return "--:--";
    const total = Math.round(secPerKm);
    const m = Math.floor(total / 60);
    const s = total % 60;
    return `${m}:${String(s).padStart(2, "0")}`;
  }

  async function openRouteModal(run) {
    try {
      const detail = await apiFetch(`/api/gps/sessions/${encodeURIComponent(run.gps_session_id)}`);
      const sess = detail.session;
      $("route-modal-title").textContent = `Tuyến đường GPS #${run.id} (${sess.source})`;
      $("route-modal-meta").textContent =
        `${formatDmy(run.run_date)} · ${Number(sess.distance_km).toFixed(2)} km · ` +
        `Chạy ${formatDurationMMSS(sess.moving_seconds)} · Pace TB ${formatPace(sess.avg_pace_sec_per_km)} /km · ` +
        `Leo cao +${Number(sess.elevation_gain_m || 0).toFixed(0)} m`;

      const gpxLink = $("btn-download-gpx");
      gpxLink.href = `/api/gps/sessions/${encodeURIComponent(sess.id)}/gpx`;
      gpxLink.setAttribute("download", `vietrace-${run.run_date}-${sess.id}.gpx`);

      const splitsWrap = $("route-splits-wrap");
      if (detail.splits && detail.splits.length) {
        splitsWrap.innerHTML = detail.splits
          .map(
            (sp) =>
              `<span class="split-pill"><strong>Km ${sp.km}</strong>: ${formatPace(sp.pace_sec_per_km)} /km</span>`
          )
          .join("");
      } else {
        splitsWrap.innerHTML = `<span class="kpi-sub">Điểm hợp lệ: ${sess.accepted_points} (đã lọc ${sess.filtered_points} điểm nhiễu)</span>`;
      }

      $("route-modal").classList.remove("hidden");

      if (window.L) {
        setTimeout(() => {
          if (!routeModalMap) {
            routeModalMap = L.map("route-modal-map", { zoomControl: true });
            L.tileLayer("https://{s}.tile.openstreetmap.org/{z}/{x}/{y}.png", {
              maxZoom: 19,
              attribution: "© OpenStreetMap",
            }).addTo(routeModalMap);
          }
          if (routeModalLayer) {
            routeModalLayer.remove();
            routeModalLayer = null;
          }
          routeModalMap.invalidateSize();
          const latlngs = (detail.points || []).map((p) => [p.lat, p.lon]);
          if (latlngs.length > 0) {
            routeModalLayer = L.layerGroup().addTo(routeModalMap);
            const poly = L.polyline(latlngs, { color: "#38bdf8", weight: 4 }).addTo(routeModalLayer);
            L.circleMarker(latlngs[0], {
              radius: 6,
              color: "#22c55e",
              fillColor: "#22c55e",
              fillOpacity: 1,
            })
              .bindPopup("Bắt đầu")
              .addTo(routeModalLayer);
            L.circleMarker(latlngs[latlngs.length - 1], {
              radius: 6,
              color: "#ef4444",
              fillColor: "#ef4444",
              fillOpacity: 1,
            })
              .bindPopup("Kết thúc")
              .addTo(routeModalLayer);
            routeModalMap.fitBounds(poly.getBounds(), { padding: [24, 24] });
          } else {
            routeModalMap.setView([10.7769, 106.7009], 13);
          }
        }, 60);
      }
    } catch (err) {
      showFeedback(`Không thể tải bản đồ GPS: ${err.message}`, "error");
    }
  }

  function closeRouteModal() {
    $("route-modal").classList.add("hidden");
  }

  function renderRuns(runs) {
    const tbody = $("runs-tbody");
    const realToday = todayIso();
    $("history-count").textContent = `${runs.length} buổi chạy`;
    if (!runs.length) {
      tbody.innerHTML =
        '<tr><td colspan="6" class="empty-cell">Chưa có buổi chạy nào trong giai đoạn này.</td></tr>';
      return;
    }

    // Aggregate same-day totals to highlight multi-screenshot accumulation
    const dayAgg = {};
    for (const r of runs) {
      if (!dayAgg[r.run_date]) dayAgg[r.run_date] = { count: 0, km: 0 };
      dayAgg[r.run_date].count += 1;
      dayAgg[r.run_date].km += Number(r.distance_km);
    }

    const runsById = {};
    for (const r of runs) runsById[String(r.id)] = r;

    tbody.innerHTML = runs
      .map((r) => {
        const agg = dayAgg[r.run_date];
        const multiBadge =
          agg && agg.count > 1
            ? `<span class="day-sum-tag" title="Cộng dồn nhiều ảnh/buổi trong ngày">Tổng ngày: ${agg.km.toFixed(2)} km (${agg.count} buổi)</span>`
            : "";
        let sourceHtml = `<span class="source-tag">✍️ Thủ công</span>`;
        if (r.has_gps) {
          sourceHtml = `<span class="source-tag">🏃 GPS</span><button type="button" class="btn-evidence" data-route-id="${r.id}">🗺️ Xem bản đồ</button>`;
        } else if (r.image_hash) {
          sourceHtml = `<span class="source-tag">📸 Ảnh OCR</span>${
            r.has_image
              ? `<button type="button" class="btn-evidence" data-view-id="${r.id}">🖼️ Xem ảnh</button>`
              : ""
          }`;
        }

        return `
      <tr>
        <td>#${r.id}</td>
        <td>
          <strong>${formatDmy(r.run_date)}</strong>
          ${r.run_date === realToday ? '<span class="today-tag">Hôm nay</span>' : ""}
          ${multiBadge}
        </td>
        <td>${Number(r.distance_km).toFixed(2)} km</td>
        <td>${sourceHtml}</td>
        <td>${formatDateTimeVi(r.created_at)}</td>
        <td><button class="btn btn-danger" data-delete-id="${r.id}">Xoá</button></td>
      </tr>`;
      })
      .join("");

    tbody.querySelectorAll("[data-route-id]").forEach((btn) => {
      btn.addEventListener("click", () => {
        const run = runsById[btn.getAttribute("data-route-id")];
        if (run && run.gps_session_id) openRouteModal(run);
      });
    });

    tbody.querySelectorAll("[data-view-id]").forEach((btn) => {
      btn.addEventListener("click", () => {
        const run = runsById[btn.getAttribute("data-view-id")];
        if (run && run.image_url) openEvidenceModal(run);
      });
    });

    tbody.querySelectorAll("[data-delete-id]").forEach((btn) => {
      btn.addEventListener("click", async () => {
        const id = btn.getAttribute("data-delete-id");
        const run = runsById[id];
        let msg = `Xoá vĩnh viễn buổi chạy #${id}?`;
        if (run && run.has_gps) {
          msg = `Xoá vĩnh viễn buổi chạy GPS #${id} và toàn bộ tuyến đường trên bản đồ?`;
        } else if (run && run.has_image) {
          msg = `Xoá vĩnh viễn buổi chạy #${id} và tệp ảnh bằng chứng trên ổ đĩa?`;
        }
        if (!window.confirm(msg)) return;

        try {
          await apiFetch(`/api/runs/${id}`, { method: "DELETE" });
          showFeedback(`Đã xoá vĩnh viễn buổi chạy #${id}.`, "info");
          await refreshAll();
        } catch (err) {
          showFeedback(`Xoá thất bại: ${err.message}`, "error");
        }
      });
    });
  }

  async function loadInitialConfig() {
    try {
      const cfg = await apiFetch("/api/config");
      populateSettingsForm(cfg);
    } catch (err) {
      showFeedback(`Không thể tải cấu hình: ${err.message}`, "error");
    }
  }

  async function refreshAll() {
    try {
      const realToday = todayIso();
      const [stats, runsResp] = await Promise.all([
        apiFetch(
          `/api/stats?cycle_date=${encodeURIComponent(currentCycleDate)}&date=${encodeURIComponent(realToday)}`
        ),
        apiFetch(`/api/runs?cycle_date=${encodeURIComponent(currentCycleDate)}`),
      ]);
      goalConfig.cycle_days = stats.cycle_days;
      goalConfig.target_km = stats.target_km;
      goalConfig.mode = stats.mode;
      renderStats(stats);
      renderRuns(runsResp.runs || []);
      await refreshChartView();
    } catch (err) {
      showFeedback(`Không thể tải dữ liệu từ C++ Server: ${err.message}`, "error");
    }
  }

  async function handleImageFile(file) {
    if (!file) return;
    clearFeedback();
    $("confirm-form").classList.add("hidden");
    $("extract-loading").classList.remove("hidden");

    const previewUrl = URL.createObjectURL(file);
    $("image-preview").src = previewUrl;

    try {
      const bytes = await file.arrayBuffer();
      const result = await apiFetch("/api/extract", {
        method: "POST",
        headers: { "Content-Type": file.type || "application/octet-stream" },
        body: bytes,
      });

      $("confirm-date").value = result.run_date || todayIso();
      $("confirm-km").value = Number(result.distance_km || 0).toFixed(2);
      $("confirm-hash").value = result.image_hash || "";
      updateDmyHints();

      const realToday = todayIso();
      const isToday = result.is_today !== undefined ? result.is_today : result.run_date === realToday;
      const notTodayEl = $("not-today-warning");
      if (!isToday) {
        notTodayEl.textContent = `🚫 Ảnh có ngày ${formatDmy(result.run_date)}, không phải hôm nay (${formatDmy(realToday)}). Chỉ chấp nhận ảnh chụp của ngày hôm nay!`;
        notTodayEl.classList.remove("hidden");
      } else {
        notTodayEl.classList.add("hidden");
      }

      if (result.is_duplicate) {
        $("duplicate-warning").classList.remove("hidden");
      } else {
        $("duplicate-warning").classList.add("hidden");
      }

      $("btn-confirm-save").disabled = Boolean(result.is_duplicate || !isToday);
      $("confirm-form").classList.remove("hidden");
    } catch (err) {
      showFeedback(`Trích xuất ảnh thất bại: ${err.message}`, "error");
    } finally {
      $("extract-loading").classList.add("hidden");
    }
  }

  function bindEvents() {
    // Cycle navigation shifts dynamically by configured cycle_days
    $("btn-prev-cycle").addEventListener("click", () => {
      const step = Math.max(1, Number(goalConfig.cycle_days) || 14);
      currentCycleDate = shiftIsoDate(currentCycleDate, -step);
      refreshAll();
    });
    $("btn-next-cycle").addEventListener("click", () => {
      const step = Math.max(1, Number(goalConfig.cycle_days) || 14);
      currentCycleDate = shiftIsoDate(currentCycleDate, step);
      refreshAll();
    });
    $("btn-today").addEventListener("click", () => {
      currentCycleDate = todayIso();
      refreshAll();
    });

    // Multi-view chart switcher & navigation
    $("view-day").addEventListener("click", () => setChartView("day"));
    $("view-week").addEventListener("click", () => setChartView("week"));
    $("view-month").addEventListener("click", () => setChartView("month"));

    $("btn-chart-prev").addEventListener("click", () => {
      if (chartView === "day") chartAnchorDate = shiftIsoDate(chartAnchorDate, -1);
      else if (chartView === "week") chartAnchorDate = shiftIsoDate(chartAnchorDate, -7);
      else chartAnchorDate = shiftMonthIso(chartAnchorDate, -1);
      refreshChartView();
    });
    $("btn-chart-next").addEventListener("click", () => {
      if (chartView === "day") chartAnchorDate = shiftIsoDate(chartAnchorDate, 1);
      else if (chartView === "week") chartAnchorDate = shiftIsoDate(chartAnchorDate, 7);
      else chartAnchorDate = shiftMonthIso(chartAnchorDate, 1);
      refreshChartView();
    });
    $("btn-chart-today").addEventListener("click", () => {
      chartAnchorDate = todayIso();
      refreshChartView();
    });

    // Settings panel toggle & presets
    $("btn-toggle-settings").addEventListener("click", () => {
      $("settings-panel").classList.toggle("hidden");
    });
    $("btn-close-settings").addEventListener("click", () => {
      $("settings-panel").classList.add("hidden");
    });

    document.querySelectorAll("[data-preset-days]").forEach((chip) => {
      chip.addEventListener("click", () => {
        $("cfg-days").value = chip.getAttribute("data-preset-days");
        $("cfg-target-km").value = chip.getAttribute("data-preset-km");
        updateSettingsPacePreview();
      });
    });

    $("btn-set-start-today").addEventListener("click", () => {
      $("cfg-start-date").value = todayIso();
      updateSettingsPacePreview();
    });

    ["cfg-mode", "cfg-start-date", "cfg-days", "cfg-target-km"].forEach((id) => {
      $(id).addEventListener("input", updateSettingsPacePreview);
      $(id).addEventListener("change", updateSettingsPacePreview);
    });

    $("settings-form").addEventListener("submit", async (e) => {
      e.preventDefault();
      try {
        const payload = {
          mode: $("cfg-mode").value,
          cycle_start_date: $("cfg-start-date").value || todayIso(),
          cycle_days: parseInt($("cfg-days").value, 10),
          target_km: parseFloat($("cfg-target-km").value),
        };
        const res = await apiFetch("/api/config", {
          method: "POST",
          headers: { "Content-Type": "application/json" },
          body: JSON.stringify(payload),
        });
        populateSettingsForm(res.config);
        $("settings-panel").classList.add("hidden");
        currentCycleDate = todayIso();
        showFeedback(
          `Đã cập nhật mục tiêu: ${payload.cycle_days} ngày · ${payload.target_km} km.`,
          "success"
        );
        await refreshAll();
      } catch (err) {
        showFeedback(`Lưu cấu hình thất bại: ${err.message}`, "error");
      }
    });

    // Tabs (GPS | OCR | Manual)
    function switchRecordTab(tabName) {
      $("tab-gps").classList.toggle("active", tabName === "gps");
      $("tab-ocr").classList.toggle("active", tabName === "ocr");
      $("tab-manual").classList.toggle("active", tabName === "manual");
      $("panel-gps").classList.toggle("hidden", tabName !== "gps");
      $("panel-ocr").classList.toggle("hidden", tabName !== "ocr");
      $("manual-form").classList.toggle("hidden", tabName !== "manual");
      if (tabName === "gps" && liveMap) {
        setTimeout(() => liveMap.invalidateSize(), 50);
      }
      if (tabName === "manual") {
        if (!$("manual-date").value) $("manual-date").value = todayIso();
        updateDmyHints();
      }
    }

    $("tab-gps").addEventListener("click", () => switchRecordTab("gps"));
    $("tab-ocr").addEventListener("click", () => switchRecordTab("ocr"));
    $("tab-manual").addEventListener("click", () => switchRecordTab("manual"));

    $("btn-manual-today").addEventListener("click", () => {
      $("manual-date").value = todayIso();
      updateDmyHints();
    });
    $("manual-date").addEventListener("input", updateDmyHints);
    $("confirm-date").addEventListener("input", updateDmyHints);

    // Dropzone
    const dropzone = $("dropzone");
    const fileInput = $("file-input");

    fileInput.addEventListener("change", (e) => {
      if (e.target.files && e.target.files[0]) {
        handleImageFile(e.target.files[0]);
      }
    });

    dropzone.addEventListener("dragover", (e) => {
      e.preventDefault();
      dropzone.classList.add("dragover");
    });
    dropzone.addEventListener("dragleave", () => dropzone.classList.remove("dragover"));
    dropzone.addEventListener("drop", (e) => {
      e.preventDefault();
      dropzone.classList.remove("dragover");
      if (e.dataTransfer.files && e.dataTransfer.files[0]) {
        handleImageFile(e.dataTransfer.files[0]);
      }
    });

    // Confirm OCR save
    $("confirm-form").addEventListener("submit", async (e) => {
      e.preventDefault();
      try {
        const runDate = $("confirm-date").value;
        if (runDate !== todayIso()) {
          showFeedback(
            `Chỉ cho phép lưu ảnh chụp của ngày hôm nay (${formatDmy(todayIso())}).`,
            "error"
          );
          return;
        }
        const payload = {
          run_date: runDate,
          distance_km: parseFloat($("confirm-km").value),
          image_hash: $("confirm-hash").value,
        };
        await apiFetch("/api/runs", {
          method: "POST",
          headers: { "Content-Type": "application/json" },
          body: JSON.stringify(payload),
        });
        $("confirm-form").classList.add("hidden");
        $("file-input").value = "";
        showFeedback(
          `Đã lưu buổi chạy ngày ${formatDmy(payload.run_date)} (${payload.distance_km} km).`,
          "success"
        );
        currentCycleDate = payload.run_date;
        chartAnchorDate = payload.run_date;
        await refreshAll();
      } catch (err) {
        showFeedback(`Lưu thất bại: ${err.message}`, "error");
      }
    });

    $("btn-cancel-confirm").addEventListener("click", async () => {
      const pendingHash = $("confirm-hash").value;
      if (pendingHash) {
        await apiFetch(`/api/extract/${encodeURIComponent(pendingHash)}`, {
          method: "DELETE",
        }).catch(() => {});
      }
      $("confirm-form").classList.add("hidden");
      $("file-input").value = "";
      $("confirm-hash").value = "";
      clearFeedback();
    });

    // Evidence & Route Modals close
    $("btn-close-modal").addEventListener("click", closeEvidenceModal);
    $("modal-backdrop").addEventListener("click", closeEvidenceModal);
    $("btn-close-route-modal").addEventListener("click", closeRouteModal);
    $("route-modal-backdrop").addEventListener("click", closeRouteModal);
    document.addEventListener("keydown", (e) => {
      if (e.key === "Escape") {
        closeEvidenceModal();
        closeRouteModal();
      }
    });

    // Manual save
    $("manual-form").addEventListener("submit", async (e) => {
      e.preventDefault();
      try {
        const runDate = $("manual-date").value;
        if (runDate > todayIso()) {
          showFeedback("Không thể lưu buổi chạy cho ngày trong tương lai.", "error");
          return;
        }
        const payload = {
          run_date: runDate,
          distance_km: parseFloat($("manual-km").value),
        };
        await apiFetch("/api/runs", {
          method: "POST",
          headers: { "Content-Type": "application/json" },
          body: JSON.stringify(payload),
        });
        $("manual-km").value = "";
        showFeedback(
          `Đã lưu buổi chạy ngày ${formatDmy(payload.run_date)} (${payload.distance_km} km).`,
          "success"
        );
        currentCycleDate = payload.run_date;
        chartAnchorDate = payload.run_date;
        await refreshAll();
      } catch (err) {
        showFeedback(`Lưu thất bại: ${err.message}`, "error");
      }
    });
  }

  // ===========================================================================
  // Live Multi-Device GPS Runner (Web Geolocation + Capacitor + OwnTracks/GPX)
  // ===========================================================================
  let liveMap = null;
  let livePolyline = null;
  let liveMarker = null;
  let activeGpsSession = null;
  let browserWatchId = null;
  let capacitorWatcherId = null;
  let wakeLockSentinel = null;
  let gpsSyncInterval = null;
  let gpsTimerInterval = null;
  let pendingPointQueue = [];

  const GPS_QUEUE_KEY = "vietrace_gps_queue_v1";

  function loadGpsQueue() {
    try {
      const raw = localStorage.getItem(GPS_QUEUE_KEY);
      pendingPointQueue = raw ? JSON.parse(raw) : [];
    } catch (_) {
      pendingPointQueue = [];
    }
  }

  function saveGpsQueue() {
    try {
      localStorage.setItem(GPS_QUEUE_KEY, JSON.stringify(pendingPointQueue));
    } catch (_) {}
  }

  function initLiveMap() {
    if (!window.L || liveMap) return;
    liveMap = L.map("live-gps-map", { zoomControl: true }).setView([10.7769, 106.7009], 15);
    L.tileLayer("https://{s}.tile.openstreetmap.org/{z}/{x}/{y}.png", {
      maxZoom: 19,
      attribution: "© OpenStreetMap",
    }).addTo(liveMap);
    livePolyline = L.polyline([], { color: "#22c55e", weight: 5 }).addTo(liveMap);
  }

  function updateGpsUi(detail) {
    const sess = detail ? detail.session : null;
    activeGpsSession = sess;

    const isActive = sess && sess.status === "active";
    const isPaused = sess && sess.status === "paused";
    const hasSess = Boolean(isActive || isPaused);

    $("btn-gps-start").classList.toggle("hidden", hasSess);
    $("btn-gps-pause").classList.toggle("hidden", !isActive);
    $("btn-gps-resume").classList.toggle("hidden", !isPaused);
    $("btn-gps-finish").classList.toggle("hidden", !hasSess);
    $("btn-gps-discard").classList.toggle("hidden", !hasSess);

    const sig = $("gps-signal");
    if (!hasSess) {
      $("gps-distance").innerHTML = `0.00 <small>km</small>`;
      $("gps-time").textContent = "00:00";
      $("gps-pace").innerHTML = `--:-- <small>/km</small>`;
      $("gps-points-meta").textContent = "0 điểm hợp lệ";
      sig.textContent = "GPS: Sẵn sàng";
      sig.className = "gps-signal-pill";
      if (livePolyline) livePolyline.setLatLngs([]);
      if (liveMarker) {
        liveMarker.remove();
        liveMarker = null;
      }
      return;
    }

    $("gps-distance").innerHTML = `${Number(sess.distance_km).toFixed(2)} <small>km</small>`;
    $("gps-time").textContent = formatDurationMMSS(sess.moving_seconds);
    $("gps-pace").innerHTML = `${formatPace(sess.avg_pace_sec_per_km)} <small>/km</small>`;
    $("gps-points-meta").textContent =
      `${sess.accepted_points} điểm hợp lệ (lọc ${sess.filtered_points} nhiễu)` +
      (pendingPointQueue.length ? ` · ${pendingPointQueue.length} chờ đồng bộ` : "");

    sig.textContent = isActive
      ? `LIVE (${sess.source})`
      : `TẠM DỪNG (${sess.source})`;
    sig.className = `gps-signal-pill ${isActive ? "is-live" : "is-warn"}`;

    const pts = (detail.points || []).map((p) => [p.lat, p.lon]);
    if (liveMap && livePolyline && pts.length > 0) {
      livePolyline.setLatLngs(pts);
      const last = pts[pts.length - 1];
      if (!liveMarker) {
        liveMarker = L.circleMarker(last, {
          radius: 7,
          color: "#ffffff",
          weight: 2,
          fillColor: "#38bdf8",
          fillOpacity: 1,
        }).addTo(liveMap);
      } else {
        liveMarker.setLatLng(last);
      }
      liveMap.panTo(last, { animate: true });
    }
  }

  async function acquireWakeLock() {
    if ("wakeLock" in navigator && !wakeLockSentinel) {
      try {
        wakeLockSentinel = await navigator.wakeLock.request("screen");
      } catch (_) {}
    }
  }

  async function releaseWakeLock() {
    if (wakeLockSentinel) {
      try {
        await wakeLockSentinel.release();
      } catch (_) {}
      wakeLockSentinel = null;
    }
  }

  async function flushGpsQueue() {
    if (!activeGpsSession || activeGpsSession.status !== "active" || !pendingPointQueue.length) {
      return;
    }
    const batch = pendingPointQueue.slice();
    try {
      const detail = await apiFetch(
        `/api/gps/sessions/${encodeURIComponent(activeGpsSession.id)}/points`,
        {
          method: "POST",
          headers: { "Content-Type": "application/json" },
          body: JSON.stringify({ points: batch }),
        }
      );
      pendingPointQueue = pendingPointQueue.slice(batch.length);
      saveGpsQueue();
      updateGpsUi(detail);
    } catch (_) {
      // Keep buffered offline until connection returns
    }
  }

  function handleNewPosition(lat, lon, accuracyM, altitudeM, speedMps, timestampMs) {
    if (!activeGpsSession || activeGpsSession.status !== "active") return;
    pendingPointQueue.push({
      lat,
      lon,
      accuracy_m: accuracyM || 0,
      altitude_m: altitudeM ?? null,
      speed_mps: speedMps ?? -1,
      timestamp_ms: timestampMs || Date.now(),
    });
    saveGpsQueue();
    if (accuracyM) {
      const sig = $("gps-signal");
      sig.textContent = `LIVE · Sai số ±${Math.round(accuracyM)}m`;
    }
    flushGpsQueue();
  }

  async function startLocationWatch() {
    const capBg = window.Capacitor?.Plugins?.BackgroundGeolocation;
    if (capBg) {
      try {
        capacitorWatcherId = await capBg.addWatcher(
          {
            backgroundTitle: "VietRace365 đang đo GPS",
            backgroundMessage: "Đang ghi lại hành trình chạy bộ của bạn.",
            requestPermissions: true,
            stale: false,
            distanceFilter: 3,
          },
          (loc, err) => {
            if (err || !loc) return;
            handleNewPosition(
              loc.latitude,
              loc.longitude,
              loc.accuracy,
              loc.altitude,
              loc.speed,
              loc.time
            );
          }
        );
        return;
      } catch (_) {}
    }

    if (!("geolocation" in navigator)) {
      showFeedback("Trình duyệt không hỗ trợ GPS. Hãy dùng OwnTracks/GPSLogger hoặc nhập .GPX.", "warn");
      return;
    }
    if (browserWatchId !== null) return;
    browserWatchId = navigator.geolocation.watchPosition(
      (pos) => {
        const c = pos.coords;
        handleNewPosition(
          c.latitude,
          c.longitude,
          c.accuracy,
          c.altitude,
          c.speed,
          pos.timestamp
        );
      },
      (err) => {
        $("gps-signal").textContent = `Lỗi GPS: ${err.message}`;
        $("gps-signal").className = "gps-signal-pill is-warn";
      },
      { enableHighAccuracy: true, maximumAge: 1000, timeout: 15000 }
    );
  }

  async function stopLocationWatch() {
    const capBg = window.Capacitor?.Plugins?.BackgroundGeolocation;
    if (capBg && capacitorWatcherId) {
      try {
        await capBg.removeWatcher({ id: capacitorWatcherId });
      } catch (_) {}
      capacitorWatcherId = null;
    }
    if (browserWatchId !== null && "geolocation" in navigator) {
      navigator.geolocation.clearWatch(browserWatchId);
      browserWatchId = null;
    }
    await releaseWakeLock();
  }

  async function pollActiveGpsSession() {
    try {
      const data = await apiFetch("/api/gps/sessions/active");
      if (data.active) {
        const prevStatus = activeGpsSession ? activeGpsSession.status : null;
        updateGpsUi(data);
        if (
          data.session.source === "web_gps" ||
          data.session.source === "mobile_app"
        ) {
          if (data.session.status === "active" && prevStatus !== "active") {
            await acquireWakeLock();
            await startLocationWatch();
          }
        }
      } else if (activeGpsSession) {
        await stopLocationWatch();
        updateGpsUi(null);
      }
    } catch (_) {}
  }

  function bindGpsEvents() {
    const origin = window.location.origin;
    $("owntracks-url").textContent = `${origin}/api/gps/owntracks`;
    $("gpslogger-url").textContent =
      `${origin}/api/gps/gpslogger?lat=%LAT&lon=%LON&acc=%ACC&alt=%ALT&spd=%SPD&time=%TIME`;

    $("btn-toggle-bg-guide").addEventListener("click", () => {
      $("bg-guide-box").classList.toggle("hidden");
    });

    $("btn-gps-start").addEventListener("click", async () => {
      clearFeedback();
      try {
        const isNative = Boolean(window.Capacitor?.Plugins?.BackgroundGeolocation);
        const res = await apiFetch("/api/gps/sessions", {
          method: "POST",
          headers: { "Content-Type": "application/json" },
          body: JSON.stringify({ source: isNative ? "mobile_app" : "web_gps" }),
        });
        pendingPointQueue = [];
        saveGpsQueue();
        updateGpsUi({ session: res.session, points: [], splits: [] });
        await acquireWakeLock();
        await startLocationWatch();
        showFeedback("Đã bắt đầu ghi GPS! Hãy chạy và bấm Kết thúc khi hoàn thành.", "info");
      } catch (err) {
        showFeedback(`Không thể bắt đầu GPS: ${err.message}`, "error");
      }
    });

    $("btn-gps-pause").addEventListener("click", async () => {
      if (!activeGpsSession) return;
      try {
        await flushGpsQueue();
        const res = await apiFetch(
          `/api/gps/sessions/${encodeURIComponent(activeGpsSession.id)}/pause`,
          { method: "POST" }
        );
        await stopLocationWatch();
        activeGpsSession = res.session;
        await pollActiveGpsSession();
      } catch (err) {
        showFeedback(`Tạm dừng thất bại: ${err.message}`, "error");
      }
    });

    $("btn-gps-resume").addEventListener("click", async () => {
      if (!activeGpsSession) return;
      try {
        const res = await apiFetch(
          `/api/gps/sessions/${encodeURIComponent(activeGpsSession.id)}/resume`,
          { method: "POST" }
        );
        activeGpsSession = res.session;
        await acquireWakeLock();
        await startLocationWatch();
        await pollActiveGpsSession();
      } catch (err) {
        showFeedback(`Tiếp tục thất bại: ${err.message}`, "error");
      }
    });

    $("btn-gps-finish").addEventListener("click", async () => {
      if (!activeGpsSession) return;
      try {
        await flushGpsQueue();
        const res = await apiFetch(
          `/api/gps/sessions/${encodeURIComponent(activeGpsSession.id)}/finish`,
          { method: "POST" }
        );
        await stopLocationWatch();
        pendingPointQueue = [];
        saveGpsQueue();
        updateGpsUi(null);
        showFeedback(
          `🏁 Đã lưu buổi chạy GPS: ${Number(res.run.distance_km).toFixed(2)} km!`,
          "success"
        );
        currentCycleDate = res.run.run_date;
        chartAnchorDate = res.run.run_date;
        await refreshAll();
      } catch (err) {
        showFeedback(`Không thể lưu buổi chạy GPS: ${err.message}`, "error");
      }
    });

    $("btn-gps-discard").addEventListener("click", async () => {
      if (!activeGpsSession) return;
      if (!window.confirm("Huỷ bỏ buổi chạy GPS hiện tại và xoá toàn bộ toạ độ?")) return;
      try {
        await apiFetch(`/api/gps/sessions/${encodeURIComponent(activeGpsSession.id)}`, {
          method: "DELETE",
        });
        await stopLocationWatch();
        pendingPointQueue = [];
        saveGpsQueue();
        updateGpsUi(null);
        showFeedback("Đã huỷ buổi chạy GPS.", "info");
      } catch (err) {
        showFeedback(`Huỷ thất bại: ${err.message}`, "error");
      }
    });

    $("gpx-file-input").addEventListener("change", async (e) => {
      const file = e.target.files && e.target.files[0];
      if (!file) return;
      try {
        const xml = await file.text();
        const res = await apiFetch("/api/gps/import-gpx", {
          method: "POST",
          headers: { "Content-Type": "application/gpx+xml" },
          body: xml,
        });
        showFeedback(
          `📂 Đã nhập GPX ngày ${formatDmy(res.run.run_date)}: ${Number(res.run.distance_km).toFixed(2)} km!`,
          "success"
        );
        currentCycleDate = res.run.run_date;
        chartAnchorDate = res.run.run_date;
        await refreshAll();
      } catch (err) {
        showFeedback(`Nhập file GPX thất bại: ${err.message}`, "error");
      } finally {
        e.target.value = "";
      }
    });

    window.addEventListener("online", flushGpsQueue);
  }

  document.addEventListener("DOMContentLoaded", async () => {
    if ("serviceWorker" in navigator) {
      navigator.serviceWorker.register("/sw.js").catch(() => {});
    }

    loadGpsQueue();
    initLiveMap();

    tickRealtimeClock();
    setInterval(tickRealtimeClock, 1000);
    syncDateMaxLimits();

    $("manual-date").value = todayIso();
    bindEvents();
    bindGpsEvents();
    await loadInitialConfig();
    updateDmyHints();
    await refreshAll();
    await pollActiveGpsSession();

    gpsSyncInterval = setInterval(pollActiveGpsSession, 2500);
    gpsTimerInterval = setInterval(() => {
      if (activeGpsSession && activeGpsSession.status === "active") {
        flushGpsQueue();
      }
    }, 3000);
  });
})();
