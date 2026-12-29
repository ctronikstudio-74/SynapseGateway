const state = {
  session: null,
  snapshot: null,
  series: [],
  route: "control",
};

const titles = {
  control: ["Operations", "Control"],
  alerts: ["Paging", "Alert Relay"],
  policy: ["Access", "Policy Studio"],
  ledger: ["Settlement", "Ledger Desk"],
  invoices: ["Billing", "Invoice Mill"],
  reputation: ["Trust", "Reputation Board"],
  workbench: ["Agents", "Agent Workbench"],
  settings: ["Tenant", "Settings"],
};

const liveRoutes = new Set(["control", "ledger", "alerts", "invoices", "reputation"]);

async function api(path, options) {
  const response = await fetch(path, options);
  const text = await response.text();
  try {
    return { status: response.status, body: JSON.parse(text) };
  } catch {
    return { status: response.status, body: text };
  }
}

function escapeHtml(value) {
  return String(value ?? "")
    .replaceAll("&", "&amp;")
    .replaceAll("<", "&lt;")
    .replaceAll(">", "&gt;")
    .replaceAll('"', "&quot;");
}

function pill(el, ok, label) {
  el.textContent = label;
  el.className = "pill " + (ok ? "ok" : "bad");
}

function sparkline(series, key, color) {
  if (!series.length) {
    return `<svg class="chart" viewBox="0 0 600 180"><text x="16" y="96" fill="#b3a48f">Collecting samples…</text></svg>`;
  }
  const values = series.map((row) => Number(row[key] || 0));
  const min = Math.min(...values);
  const max = Math.max(...values);
  const span = max - min || 1;
  const points = values.map((value, index) => {
    const x = (index / Math.max(values.length - 1, 1)) * 580 + 10;
    const y = 160 - ((value - min) / span) * 130;
    return `${x},${y}`;
  });
  return `<svg class="chart" viewBox="0 0 600 180">
    <polyline fill="none" stroke="${color}" stroke-width="2.5" points="${points.join(" ")}"></polyline>
  </svg>`;
}

function rate(series, key) {
  if (series.length < 2) return 0;
  const first = series[0];
  const last = series[series.length - 1];
  const dt = Math.max(1, last.ts - first.ts);
  return ((last[key] || 0) - (first[key] || 0)) / dt;
}

function renderControl() {
  const snap = state.snapshot || {};
  const status = snap.status || {};
  const metrics = snap.metrics || {};
  const series = state.series;
  const routes = status.routes || [];
  const networks = status.networks || [];
  const ledger = snap.ledger || {};
  return `
    <div class="kpis">
      <article class="card kpi"><div class="label">Uptime</div><div class="value">${status.uptime_seconds || 0}s</div><div class="hint">${escapeHtml(status.payment_wallet || "wallet pending")}</div></article>
      <article class="card kpi"><div class="label">Request rate</div><div class="value">${rate(series, "requests").toFixed(2)}/s</div><div class="hint">${metrics.requests || 0} total</div></article>
      <article class="card kpi"><div class="label">Avg latency</div><div class="value">${(metrics.avg_latency_ms || 0).toFixed(1)} ms</div><div class="hint">${status.in_flight || 0} in flight</div></article>
      <article class="card kpi"><div class="label">Settled USDC</div><div class="value">${(metrics.amount_usdc || 0).toFixed(4)}</div><div class="hint">${(ledger.verified || []).length} verified hashes</div></article>
    </div>
    <div class="grid-2">
      <article class="card"><h2>Request volume</h2>${sparkline(series, "requests", "#d4a054")}</article>
      <article class="card"><h2>Alerts</h2>
        ${snap.ok ? "" : `<p class="alert">Gateway unreachable: ${escapeHtml(snap.error || "no status")}</p>`}
        ${snap.ready_status === 200 ? `<p class="muted">Ready for paid traffic.</p>` : `<p class="alert">Gateway is not ready.</p>`}
        ${(metrics.errors || 0) > 0 ? `<p class="alert">${metrics.errors} backend or verification errors recorded.</p>` : `<p class="muted">No error counter movement in the last scrape.</p>`}
      </article>
    </div>
    <div class="grid-2" style="margin-top:14px">
      <article class="card"><h2>Routes</h2>
        <table><thead><tr><th>Path</th><th>Price</th><th>Trust</th><th>Backend</th></tr></thead>
        <tbody>${routes.map((route) => `<tr><td><code>${escapeHtml(route.path_pattern)}</code></td><td>${route.price_usdc}</td><td>${route.trust_threshold}</td><td>${escapeHtml(route.backend_url)}</td></tr>`).join("") || `<tr><td colspan="4" class="muted">No routes</td></tr>`}</tbody></table>
      </article>
      <article class="card"><h2>Networks</h2>
        <table><thead><tr><th>Network</th><th>Health</th><th>USDC</th></tr></thead>
        <tbody>${networks.map((network) => `<tr><td>${escapeHtml(network.network)}</td><td>${network.healthy ? "healthy" : "down"}</td><td><code>${escapeHtml(network.usdc_contract || "")}</code></td></tr>`).join("") || `<tr><td colspan="3" class="muted">No networks</td></tr>`}</tbody></table>
      </article>
    </div>`;
}

async function renderAlerts() {
  const payload = await api("/api/alerts");
  const alerts = (payload.body && payload.body.alerts) || [];
  const rules = (payload.body && payload.body.rules) || {};
  return `
    <div class="grid-2">
      <article class="card stack">
        <h2>Relay rules</h2>
        <form id="alert-form" class="stack">
          <input name="latency_ms" type="number" value="${rules.latency_ms || 250}" placeholder="latency ms">
          <input name="error_burst" type="number" value="${rules.error_burst || 5}" placeholder="error burst">
          <input name="refund_limit" type="number" value="${rules.refund_limit || 1}" placeholder="refund limit">
          <input name="webhook_url" value="${escapeHtml(rules.webhook_url || "")}" placeholder="https://hooks.example/ops">
          <button>Save relay</button>
        </form>
        <button class="ghost" id="alert-test">Send test page</button>
        <p class="muted" id="alert-test-result">Webhook delivery is optional. Pages still land in this history.</p>
      </article>
      <article class="card">
        <h2>Recent pages</h2>
        <table><thead><tr><th>When</th><th>Severity</th><th>Message</th></tr></thead>
        <tbody>${alerts.map((alert) => `<tr><td>${new Date(alert.ts * 1000).toLocaleTimeString()}</td><td><span class="badge ${escapeHtml(alert.severity)}">${escapeHtml(alert.severity)}</span></td><td>${escapeHtml(alert.message)}</td></tr>`).join("") || `<tr><td colspan="3" class="muted">No pages yet</td></tr>`}</tbody></table>
      </article>
    </div>`;
}

async function renderPolicy() {
  const policy = await api("/api/policy");
  const audit = await api("/api/audit");
  const denylist = (policy.body && policy.body.denylist) || [];
  const allowlists = (policy.body && policy.body.allowlists) || {};
  const allowRows = Object.entries(allowlists).flatMap(([pattern, wallets]) =>
    (wallets || []).map((wallet) => ({ pattern, wallet }))
  );
  return `
    <div class="grid-2">
      <article class="card stack">
        <h2>Denylist</h2>
        <form id="deny-form"><input name="wallet" placeholder="0x wallet" required><button>Deny wallet</button></form>
        <table><thead><tr><th>Wallet</th><th></th></tr></thead>
        <tbody>${denylist.map((wallet) => `<tr><td><code>${escapeHtml(wallet)}</code></td><td><button class="ghost" data-undeny="${escapeHtml(wallet)}">Remove</button></td></tr>`).join("") || `<tr><td colspan="2" class="muted">Empty denylist</td></tr>`}</tbody></table>
        <p class="muted">${policy.status === 200 ? "Policy loaded from the gateway admin API." : escapeHtml((policy.body && policy.body.error) || "Set admin.token on the gateway.")}</p>
      </article>
      <article class="card stack">
        <h2>Allowlist</h2>
        <form id="allow-form">
          <input name="path_pattern" placeholder="/api/.*" required>
          <input name="wallet" placeholder="0x wallet" required>
          <button>Allow wallet</button>
        </form>
        <table><thead><tr><th>Route</th><th>Wallet</th></tr></thead>
        <tbody>${allowRows.map((row) => `<tr><td><code>${escapeHtml(row.pattern)}</code></td><td><code>${escapeHtml(row.wallet)}</code></td></tr>`).join("") || `<tr><td colspan="2" class="muted">No allowlist entries</td></tr>`}</tbody></table>
        <h2>Audit</h2>
        <table><thead><tr><th>When</th><th>Action</th></tr></thead>
        <tbody>${((audit.body && audit.body.events) || []).slice(0, 8).map((event) => `<tr><td>${new Date(event.ts * 1000).toLocaleTimeString()}</td><td>${escapeHtml(event.action)}</td></tr>`).join("")}</tbody></table>
      </article>
    </div>`;
}

function renderLedger() {
  const ledger = (state.snapshot && state.snapshot.ledger) || {};
  const pending = ledger.pending || [];
  const verified = ledger.verified || [];
  const refunds = ledger.refunds || [];
  const rows = [
    ...pending.map((item) => ({ kind: "pending", ...item })),
    ...verified.map((item) => ({ kind: "verified", ...item })),
    ...refunds.map((item) => ({ kind: "refund", path: item.reason, price_usdc: item.amount_usdc, ...item })),
  ];
  return `
    <div class="kpis">
      <article class="card kpi"><div class="label">Pending</div><div class="value">${pending.length}</div></article>
      <article class="card kpi"><div class="label">Verified</div><div class="value">${verified.length}</div></article>
      <article class="card kpi"><div class="label">Refunds</div><div class="value">${refunds.length}</div></article>
      <article class="card kpi"><div class="label">Export</div><div class="value"><a class="export" href="/api/export/ledger.csv">CSV</a></div></article>
    </div>
    <article class="card">
      <h2>Settlement book</h2>
      <table><thead><tr><th>Kind</th><th>Hash</th><th>Wallet</th><th>Path</th><th>Amount</th></tr></thead>
      <tbody>${rows.map((item) => `<tr><td>${escapeHtml(item.kind)}</td><td><code>${escapeHtml(item.tx_hash || "")}</code></td><td><code>${escapeHtml(item.wallet || item.wallet_address || "")}</code></td><td>${escapeHtml(item.path || item.endpoint_path || "")}</td><td>${item.price_usdc || item.amount_usdc || ""}</td></tr>`).join("") || `<tr><td colspan="5" class="muted">No ledger rows yet</td></tr>`}</tbody></table>
    </article>`;
}

async function renderInvoices() {
  const payload = await api("/api/invoices");
  const invoices = payload.body || {};
  const statements = invoices.statements || [];
  return `
    <div class="kpis">
      <article class="card kpi"><div class="label">Wallets</div><div class="value">${invoices.wallets || 0}</div></article>
      <article class="card kpi"><div class="label">Gross USDC</div><div class="value">${Number(invoices.gross_usdc || 0).toFixed(4)}</div></article>
      <article class="card kpi"><div class="label">Refunds</div><div class="value">${Number(invoices.refunds_usdc || 0).toFixed(4)}</div></article>
      <article class="card kpi"><div class="label">Net</div><div class="value">${Number(invoices.net_usdc || 0).toFixed(4)}</div><div class="hint"><a class="export" href="/api/export/invoices.csv">Export CSV</a></div></article>
    </div>
    <article class="card">
      <h2>Wallet statements</h2>
      <table><thead><tr><th>Wallet</th><th>Calls</th><th>Gross</th><th>Refunds</th><th>Net</th></tr></thead>
      <tbody>${statements.map((row) => `<tr><td><code>${escapeHtml(row.wallet)}</code></td><td>${row.calls}</td><td>${Number(row.gross_usdc).toFixed(4)}</td><td>${Number(row.refunds_usdc).toFixed(4)}</td><td>${Number(row.net_usdc).toFixed(4)}</td></tr>`).join("") || `<tr><td colspan="5" class="muted">No settled wallets yet. Paid routes populate Invoice Mill from the ledger.</td></tr>`}</tbody></table>
    </article>`;
}

async function renderReputation() {
  const payload = await api("/api/reputation");
  const wallets = (payload.body && payload.body.wallets) || [];
  return `
    <article class="card">
      <h2>Wallet cohorts</h2>
      <table><thead><tr><th>Wallet</th><th>Score</th><th>Verified</th><th>Refunds</th><th>Runs</th><th>Advice</th><th></th></tr></thead>
      <tbody>${wallets.map((row) => `<tr>
        <td><code>${escapeHtml(row.wallet)}</code></td>
        <td>${row.score}</td>
        <td>${row.verified}</td>
        <td>${row.refunds}</td>
        <td>${row.runs}</td>
        <td><span class="badge ${escapeHtml(row.recommendation)}">${escapeHtml(row.recommendation)}</span></td>
        <td>${row.denied ? "" : `<button class="ghost" data-deny="${escapeHtml(row.wallet)}">Deny</button>`}</td>
      </tr>`).join("") || `<tr><td colspan="7" class="muted">No wallet activity yet. Signed workbench calls appear here.</td></tr>`}</tbody></table>
    </article>`;
}

async function renderWorkbench() {
  const quote = await api("/api/quote?path=/api/hello");
  const runs = await api("/api/runs");
  return `
    <div class="grid-2">
      <article class="card stack">
        <h2>Signed lab call</h2>
        <form id="work-form" class="stack">
          <input name="path" value="/api/hello">
          <select name="method"><option>GET</option><option>POST</option></select>
          <textarea name="body" placeholder="optional body"></textarea>
          <input name="tx_hash" placeholder="optional payment hash">
          <button>Execute signed call</button>
        </form>
        <div class="pre" id="work-result">Quote: ${escapeHtml(JSON.stringify(quote.body, null, 2))}</div>
      </article>
      <article class="card">
        <h2>Recent runs</h2>
        <table><thead><tr><th>Path</th><th>Status</th><th>ms</th></tr></thead>
        <tbody>${((runs.body && runs.body.runs) || []).map((run) => `<tr><td>${escapeHtml(run.path)}</td><td>${run.status}</td><td>${Number(run.duration_ms).toFixed(1)}</td></tr>`).join("") || `<tr><td colspan="3" class="muted">No runs yet</td></tr>`}</tbody></table>
      </article>
    </div>`;
}

function renderSettings() {
  const session = state.session || {};
  const settings = session.settings || {};
  const license = session.license || {};
  return `
    <div class="grid-2">
      <article class="card stack">
        <h2>Gateway connection</h2>
        <form id="settings-form" class="stack">
          <input name="gateway_url" value="${escapeHtml(settings.gateway_url || "")}">
          <input name="metrics_url" value="${escapeHtml(settings.metrics_url || "")}">
          <input name="admin_token" placeholder="admin token" value="">
          <button>Save connection</button>
        </form>
      </article>
      <article class="card stack">
        <h2>Commercial license</h2>
        <p>${escapeHtml(license.kind || "trial")} · ${escapeHtml(license.customer || "Evaluation")}</p>
        <form id="license-form"><input name="key" placeholder="SE-..."><button>Activate</button></form>
        <p class="muted">Evaluation key for this build: <code>${escapeHtml(session.demo_license || "")}</code></p>
        <p class="muted">CTronik Studio software production. ${escapeHtml(session.author || "Ivan Rovano")} · ${escapeHtml(session.contact || "ctronikstudio@gmail.com")}</p>
        <p class="muted">SynapseGateway remains GPL-3.0-only free software. This suite is commercially licensed.</p>
      </article>
    </div>`;
}

async function draw() {
  const route = (location.hash.replace("#/", "") || "control");
  state.route = titles[route] ? route : "control";
  document.getElementById("eyebrow").textContent = titles[state.route][0];
  document.getElementById("title").textContent = titles[state.route][1];
  document.querySelectorAll("[data-nav]").forEach((link) => {
    link.classList.toggle("active", link.dataset.nav === state.route);
  });
  const view = document.getElementById("view");
  if (state.route === "control") view.innerHTML = renderControl();
  if (state.route === "alerts") view.innerHTML = await renderAlerts();
  if (state.route === "policy") view.innerHTML = await renderPolicy();
  if (state.route === "ledger") view.innerHTML = renderLedger();
  if (state.route === "invoices") view.innerHTML = await renderInvoices();
  if (state.route === "reputation") view.innerHTML = await renderReputation();
  if (state.route === "workbench") view.innerHTML = await renderWorkbench();
  if (state.route === "settings") view.innerHTML = renderSettings();
  bind();
}

function bind() {
  const deny = document.getElementById("deny-form");
  if (deny) deny.onsubmit = async (event) => {
    event.preventDefault();
    await api("/api/policy/deny", { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify({ wallet: deny.wallet.value }) });
    draw();
  };
  document.querySelectorAll("[data-undeny]").forEach((button) => {
    button.onclick = async () => {
      await api("/api/policy/deny", { method: "DELETE", headers: { "Content-Type": "application/json" }, body: JSON.stringify({ wallet: button.dataset.undeny }) });
      draw();
    };
  });
  document.querySelectorAll("[data-deny]").forEach((button) => {
    button.onclick = async () => {
      await api("/api/policy/deny", { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify({ wallet: button.dataset.deny }) });
      draw();
    };
  });
  const allow = document.getElementById("allow-form");
  if (allow) allow.onsubmit = async (event) => {
    event.preventDefault();
    await api("/api/policy/allow", { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify({ wallet: allow.wallet.value, path_pattern: allow.path_pattern.value }) });
    draw();
  };
  const work = document.getElementById("work-form");
  if (work) work.onsubmit = async (event) => {
    event.preventDefault();
    const result = await api("/api/workbench/call", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ path: work.path.value, method: work.method.value, body: work.body.value, tx_hash: work.tx_hash.value, sign: true }),
    });
    document.getElementById("work-result").textContent = JSON.stringify(result.body, null, 2);
  };
  const settings = document.getElementById("settings-form");
  if (settings) settings.onsubmit = async (event) => {
    event.preventDefault();
    const payload = { gateway_url: settings.gateway_url.value, metrics_url: settings.metrics_url.value };
    if (settings.admin_token.value) payload.admin_token = settings.admin_token.value;
    await api("/api/settings", { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(payload) });
    await refresh();
  };
  const license = document.getElementById("license-form");
  if (license) license.onsubmit = async (event) => {
    event.preventDefault();
    await api("/api/license", { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify({ key: license.key.value }) });
    await refresh();
    await draw();
  };
  const alerts = document.getElementById("alert-form");
  if (alerts) alerts.onsubmit = async (event) => {
    event.preventDefault();
    await api("/api/alerts/rules", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({
        latency_ms: Number(alerts.latency_ms.value),
        error_burst: Number(alerts.error_burst.value),
        refund_limit: Number(alerts.refund_limit.value),
        webhook_url: alerts.webhook_url.value,
      }),
    });
    draw();
  };
  const test = document.getElementById("alert-test");
  if (test) test.onclick = async () => {
    const result = await api("/api/alerts/test", { method: "POST", headers: { "Content-Type": "application/json" }, body: "{}" });
    const box = document.getElementById("alert-test-result");
    if (box) box.textContent = result.body.delivered ? "Test page delivered to the webhook." : "Test page stored. No webhook accepted the delivery.";
    draw();
  };
}

async function refresh() {
  const session = await api("/api/session");
  const snapshot = await api("/api/snapshot");
  const series = await api("/api/series?minutes=60");
  state.session = session.body;
  state.snapshot = snapshot.body;
  state.series = (series.body && series.body.series) || [];
  const license = (session.body && session.body.license) || {};
  const licensePill = document.getElementById("license-pill");
  licensePill.textContent = license.kind === "commercial" ? `Licensed · ${license.customer}` : "Evaluation";
  licensePill.className = "pill " + (license.ok ? "ok" : "warn");
  const snap = state.snapshot || {};
  pill(document.getElementById("live-pill"), snap.live_status === 200, "live");
  pill(document.getElementById("ready-pill"), snap.ready_status === 200, "ready");
  pill(document.getElementById("health-pill"), snap.health_status === 200, "health");
  if (liveRoutes.has(state.route) || !document.getElementById("view").innerHTML) {
    await draw();
  }
}

window.addEventListener("hashchange", draw);
refresh();
setInterval(refresh, 4000);
