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
        const sourceHtml = r.image_hash
          ? `<span class="source-tag">📸 Ảnh OCR</span>${
              r.has_image
                ? `<button type="button" class="btn-evidence" data-view-id="${r.id}">🖼️ Xem ảnh</button>`
                : ""
            }`
          : `<span class="source-tag">✍️ Thủ công</span>`;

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
        const msg =
          run && run.has_image
            ? `Xoá vĩnh viễn buổi chạy #${id} và tệp ảnh bằng chứng trên ổ đĩa?`
            : `Xoá vĩnh viễn buổi chạy #${id}?`;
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

    // Tabs
    $("tab-ocr").addEventListener("click", () => {
      $("tab-ocr").classList.add("active");
      $("tab-manual").classList.remove("active");
      $("panel-ocr").classList.remove("hidden");
      $("manual-form").classList.add("hidden");
    });
    $("tab-manual").addEventListener("click", () => {
      $("tab-manual").classList.add("active");
      $("tab-ocr").classList.remove("active");
      $("manual-form").classList.remove("hidden");
      $("panel-ocr").classList.add("hidden");
      if (!$("manual-date").value) $("manual-date").value = todayIso();
      updateDmyHints();
    });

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

    // Evidence Lightbox modal close
    $("btn-close-modal").addEventListener("click", closeEvidenceModal);
    $("modal-backdrop").addEventListener("click", closeEvidenceModal);
    document.addEventListener("keydown", (e) => {
      if (e.key === "Escape") closeEvidenceModal();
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

  document.addEventListener("DOMContentLoaded", async () => {
    tickRealtimeClock();
    setInterval(tickRealtimeClock, 1000);
    syncDateMaxLimits();

    $("manual-date").value = todayIso();
    bindEvents();
    await loadInitialConfig();
    updateDmyHints();
    await refreshAll();
  });
})();
