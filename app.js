const clock = document.querySelector('#clock');
const dialog = document.querySelector('#incidentDialog');
const form = document.querySelector('#incidentForm');
const incidentList = document.querySelector('#incidentList');
const activityLog = document.querySelector('#activityLog');
const toast = document.querySelector('#toast');
let toastTimer;
let localIncidents = [];

function updateClock() {
  clock.textContent = new Intl.DateTimeFormat('en-IN', { hour: '2-digit', minute: '2-digit', second: '2-digit', hour12: false }).format(new Date()) + ' IST';
}
updateClock();
setInterval(updateClock, 1000);

function announce(message) {
  toast.textContent = message;
  toast.classList.add('show');
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => toast.classList.remove('show'), 2800);
}

function safeText(element, text) { element.textContent = text; return element; }
function addActivity(message, warning = false) {
  const row = document.createElement('div'); row.className = 'activity-row';
  const time = document.createElement('time');
  time.textContent = new Intl.DateTimeFormat('en-IN', { hour: '2-digit', minute: '2-digit', second: '2-digit', hour12: false }).format(new Date());
  const dot = document.createElement('i'); dot.className = `activity-dot${warning ? ' amber-dot' : ''}`;
  const text = document.createElement('p'); safeText(text, message);
  row.append(time, dot, text); activityLog.prepend(row);
  while (activityLog.children.length > 5) activityLog.lastElementChild.remove();
}

function renderIncident(incident) {
  const severity = Number(incident.severity);
  const row = document.createElement('article'); row.className = 'incident';
  const bar = document.createElement('span'); bar.className = `severity-bar ${severity === 3 ? 'sev-critical' : severity === 2 ? 'sev-high' : 'sev-medium'}`; bar.setAttribute('aria-hidden', 'true');
  const main = document.createElement('div'); main.className = 'incident-main';
  const title = document.createElement('div'); title.className = 'incident-title';
  const type = document.createElement('span'); type.className = `type-dot ${incident.type.toLowerCase().includes('flood') ? 'flood' : incident.type.toLowerCase().includes('fire') ? 'fire' : 'medical'}`;
  const titleText = document.createTextNode(incident.type);
  const tag = document.createElement('span'); tag.className = `tag ${severity === 3 ? 'tag-critical' : severity === 2 ? 'tag-high' : 'tag-medium'}`; safeText(tag, severity === 3 ? 'CRITICAL' : severity === 2 ? 'HIGH' : 'MODERATE');
  title.append(type, titleText, tag);
  const place = document.createElement('p'); safeText(place, `${incident.location} · ${incident.people} people affected`);
  main.append(title, place);
  const score = document.createElement('div'); score.className = 'incident-score';
  const points = document.createElement('strong'); safeText(points, String(incident.score));
  const label = document.createElement('small'); safeText(label, 'RISK'); score.append(points, label);
  row.append(bar, main, score); incidentList.prepend(row);
  [...incidentList.querySelectorAll('.incident')]
    .sort((a, b) => Number(b.querySelector('.incident-score strong').textContent) - Number(a.querySelector('.incident-score strong').textContent))
    .forEach(item => incidentList.append(item));
  const count = incidentList.querySelectorAll('.incident').length;
  document.querySelector('#openCount').textContent = String(count).padStart(2, '0');
  document.querySelector('#queueCount').textContent = `${String(count).padStart(2, '0')} OPEN`;
}

async function sendToCpp(path, data) {
  try {
    const response = await fetch(path, { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(data) });
    if (response.ok) return await response.json();
  } catch { /* Opening index.html directly uses the local demo mode. */ }
  return null;
}

document.querySelector('#report').addEventListener('click', () => dialog.showModal());
document.querySelector('#closeDialog').addEventListener('click', () => dialog.close());
document.querySelector('#cancelDialog').addEventListener('click', () => dialog.close());
dialog.addEventListener('click', event => { if (event.target === dialog) dialog.close(); });

form.addEventListener('submit', async event => {
  event.preventDefault();
  const incident = {
    type: document.querySelector('#type').value,
    location: document.querySelector('#location').value.trim(),
    people: Number(document.querySelector('#people').value),
    severity: Number(document.querySelector('#severityInput').value)
  };
  if (!incident.location || incident.people < 1) return;
  const result = await sendToCpp('/api/incidents', incident);
  const newIncident = result?.incident ?? { ...incident, score: Math.min(99, incident.severity * 21 + Math.min(incident.people, 40) + 5) };
  localIncidents.push(newIncident);
  renderIncident(newIncident);
  addActivity(`New ${incident.type.toLowerCase()} reported · ${incident.location} · risk ${newIncident.score}`, true);
  dialog.close(); form.reset(); announce(result ? 'Incident added and prioritized by C++ dispatch core.' : 'Incident added to the local demo queue.');
});

document.querySelector('#simulate').addEventListener('click', async () => {
  const result = await sendToCpp('/api/simulate', {});
  if (result?.incident) {
    renderIncident(result.incident);
    addActivity(`Simulation: ${result.incident.type} reported · ${result.incident.location} · risk ${result.incident.score}`, true);
    announce('Simulation event created by the C++ dispatch core.'); return;
  }
  const types = ['Flash flood', 'Structure fire', 'Earthquake damage', 'Road collision'];
  const places = ['East Market', 'North Ward', 'Central Crossing', 'West Clinic'];
  const incident = { type: types[Math.floor(Math.random() * types.length)], location: places[Math.floor(Math.random() * places.length)], people: Math.floor(Math.random() * 24) + 2, severity: Math.ceil(Math.random() * 3) };
  incident.score = Math.min(99, incident.severity * 21 + Math.min(incident.people, 40) + 5);
  renderIncident(incident); addActivity(`Simulation: ${incident.type} reported · ${incident.location} · risk ${incident.score}`, true); announce('Simulation event added to the demo queue.');
});

document.querySelector('#toggleBlock').addEventListener('click', async event => {
  const result = await sendToCpp('/api/roads/block', {});
  const blocked = document.querySelector('.blocked-road');
  const nowBlocked = blocked.dataset.active !== 'true';
  blocked.dataset.active = String(nowBlocked);
  blocked.style.opacity = nowBlocked ? '1' : '.2';
  event.currentTarget.textContent = nowBlocked ? '✓ Road marked blocked' : '＋ Mark road blocked';
  addActivity(nowBlocked ? 'River Road marked blocked · alternate route recalculated' : 'River Road reopened · route network updated', true);
  announce(result?.message ?? (nowBlocked ? 'Road marked blocked in the simulated map.' : 'Road reopened in the simulated map.'));
});

document.querySelector('#sortQueue').addEventListener('click', () => {
  const rows = [...incidentList.querySelectorAll('.incident')];
  rows.sort((a, b) => Number(b.querySelector('.incident-score strong').textContent) - Number(a.querySelector('.incident-score strong').textContent));
  rows.forEach(row => incidentList.append(row));
  announce('Priority queue reordered by risk score.');
});

// Refresh from the C++ server when the site is served by it. Direct file previews stay usable.
fetch('/api/state').then(response => response.ok ? response.json() : null).then(state => {
  if (!state?.incidents?.length) return;
  incidentList.replaceChildren();
  [...state.incidents].sort((a, b) => b.score - a.score).forEach(renderIncident);
}).catch(() => {});

