const areaLocations = {
  'Avadi Town Centre': { lat: 13.1147, lon: 80.1098 },
  'Avadi Railway Station': { lat: 13.1182, lon: 80.1016 },
  'Avadi Bus Terminus': { lat: 13.1193, lon: 80.0943 },
  'HVF Estate': { lat: 13.1306, lon: 80.1107 },
  'Paruthipattu Lake': { lat: 13.1070, lon: 80.1060 },
  'Kamaraj Nagar': { lat: 13.1028, lon: 80.1062 },
  'Thirumullaivoyal': { lat: 13.1260, lon: 80.1230 }
};
const avadiRoads = [
  ['Avadi Railway Station', 'Avadi Town Centre', 2], ['Avadi Railway Station', 'Avadi Bus Terminus', 3],
  ['Avadi Town Centre', 'Avadi Bus Terminus', 2], ['Avadi Town Centre', 'HVF Estate', 3],
  ['Avadi Town Centre', 'Kamaraj Nagar', 3], ['Kamaraj Nagar', 'Paruthipattu Lake', 2],
  ['Avadi Town Centre', 'Thirumullaivoyal', 3], ['Avadi Bus Terminus', 'HVF Estate', 4],
  ['Paruthipattu Lake', 'Thirumullaivoyal', 5]
];
const baseState = {
  incidents: [
    { id: 'INC-1', type: 'Structure fire', location: 'Avadi Bus Terminus', people: 18, severity: 3, score: 94, lat: 13.1193, lon: 80.0943, resolved: false, resourceKey: 'fire', assignedUnit: 'Fire truck 02' },
    { id: 'INC-2', type: 'Flash flood', location: 'Paruthipattu Lake', people: 32, severity: 3, score: 88, lat: 13.1070, lon: 80.1060, resolved: false, resourceKey: 'boat', assignedUnit: 'Rescue boat 01' },
    { id: 'INC-3', type: 'Road collision', location: 'Avadi Railway Station', people: 4, severity: 2, score: 67, lat: 13.1182, lon: 80.1016, resolved: false, resourceKey: 'ambulance', assignedUnit: 'Ambulance 03' },
    { id: 'INC-4', type: 'Medical assistance', location: 'HVF Estate', people: 1, severity: 1, score: 31, lat: 13.1306, lon: 80.1107, resolved: false, resourceKey: 'medical', assignedUnit: 'Medical team 01' }
  ],
  resources: [
    { key: 'ambulance', name: 'Ambulances', available: 3, total: 6, icon: '✚', tone: '' },
    { key: 'fire', name: 'Fire trucks', available: 2, total: 4, icon: '♨', tone: 'orange' },
    { key: 'boat', name: 'Rescue boats', available: 1, total: 2, icon: '⌁', tone: 'blue' },
    { key: 'medical', name: 'Medical teams', available: 3, total: 5, icon: '◇', tone: 'purple' }
  ],
  blockedRoads: [],
  activities: [
    { time: '14:32:08', message: 'Fire truck 02 dispatched to Avadi Bus Terminus', tone: '' },
    { time: '14:29:41', message: 'Avadi Main Road checked · alternate routes ready', tone: 'amber' },
    { time: '14:26:13', message: 'Rescue boat 01 assigned near Paruthipattu Lake', tone: 'blue' }
  ],
  responseTimes: [11, 9, 10, 7, 8, 6],
  nextId: 5,
  simulationStep: 0
};
const storageKey = 'beacon-avadi-demo-v2';
const clock = document.querySelector('#clock');
const dialog = document.querySelector('#incidentDialog');
const form = document.querySelector('#incidentForm');
const incidentList = document.querySelector('#incidentList');
const activityLog = document.querySelector('#activityLog');
const toast = document.querySelector('#toast');
let state = null;
let apiReady = false;
let toastTimer;
let map;
let mapIncidents;
let mapUnits;
let mapRoutes;
let mapBlocks;

function updateClock() {
  clock.textContent = new Intl.DateTimeFormat('en-IN', { hour: '2-digit', minute: '2-digit', second: '2-digit', hour12: false }).format(new Date()) + ' IST';
}
updateClock();
setInterval(updateClock, 1000);

function announce(message) {
  toast.textContent = message;
  toast.classList.add('show');
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => toast.classList.remove('show'), 3200);
}
function timeNow() {
  return new Intl.DateTimeFormat('en-IN', { hour: '2-digit', minute: '2-digit', second: '2-digit', hour12: false }).format(new Date());
}
function deepCopy(value) { return JSON.parse(JSON.stringify(value)); }
function saveLocal() {
  if (!apiReady) { try { localStorage.setItem(storageKey, JSON.stringify(state)); } catch { /* Keep changes for the current tab if storage is unavailable. */ } }
}
function getLocalState() {
  try {
    const saved = JSON.parse(localStorage.getItem(storageKey));
    if (saved?.version === 2 && Array.isArray(saved.incidents) && Array.isArray(saved.resources)) return saved;
  } catch { /* Start with sample state if browser storage is unavailable. */ }
  const initial = deepCopy(baseState); initial.version = 2; return initial;
}
function setText(id, value) { document.getElementById(id).textContent = value; }
function make(tag, className, text) {
  const element = document.createElement(tag);
  if (className) element.className = className;
  if (text !== undefined) element.textContent = text;
  return element;
}

function renderIncidents() {
  const open = state.incidents.filter(item => !item.resolved).sort((a, b) => b.score - a.score);
  incidentList.replaceChildren();
  if (!open.length) incidentList.append(make('p', 'empty-state', 'No open incidents. New reports will appear here.'));
  for (const item of open) {
    const row = make('article', 'incident'); row.dataset.id = item.id;
    const bar = make('span', `severity-bar ${item.severity === 3 ? 'sev-critical' : item.severity === 2 ? 'sev-high' : 'sev-medium'}`); bar.setAttribute('aria-hidden', 'true');
    const main = make('div', 'incident-main');
    const title = make('div', 'incident-title');
    const typeClass = item.type.toLowerCase().includes('flood') ? 'flood' : item.type.toLowerCase().includes('fire') ? 'fire' : 'medical';
    title.append(make('span', `type-dot ${typeClass}`), document.createTextNode(item.type));
    title.append(make('span', `tag ${item.severity === 3 ? 'tag-critical' : item.severity === 2 ? 'tag-high' : 'tag-medium'}`, item.severity === 3 ? 'CRITICAL' : item.severity === 2 ? 'HIGH' : 'MODERATE'));
    main.append(title, make('p', '', `${item.location} · ${item.people} people affected`));
    const assignment = make('p', 'assignment', item.assignedUnit ? `Assigned: ${item.assignedUnit}` : 'Waiting for an available unit'); main.append(assignment);
    const side = make('div', 'incident-action');
    const score = make('div', 'incident-score'); score.append(make('strong', '', String(item.score)), make('small', '', 'RISK'));
    const resolve = make('button', 'resolve-button', 'Resolve'); resolve.type = 'button'; resolve.dataset.resolve = item.id; resolve.setAttribute('aria-label', `Mark ${item.type} at ${item.location} as resolved`);
    side.append(score, resolve); row.append(bar, main, side); incidentList.append(row);
  }
  setText('queueCount', `${String(open.length).padStart(2, '0')} OPEN`);
  setText('queueUpdated', `Updated ${timeNow()}`);
}

function renderResources() {
  const list = document.querySelector('#resourceList'); list.replaceChildren();
  for (const resource of state.resources) {
    const row = make('div', 'resource');
    row.append(make('span', `resource-icon ${resource.tone}`, resource.icon));
    const name = make('span', 'resource-name', resource.name); name.append(make('small', '', `${resource.total} total`));
    const available = make('span', 'resource-availability'); available.append(make('b', '', String(resource.available)), document.createTextNode(' free'));
    const meter = make('div', 'meter'); const fill = make('i'); fill.style.width = `${resource.total ? Math.round(100 * resource.available / resource.total) : 0}%`; meter.append(fill);
    row.append(name, available, meter); list.append(row);
  }
  const available = state.resources.reduce((sum, resource) => sum + resource.available, 0);
  const total = state.resources.reduce((sum, resource) => sum + resource.total, 0);
  setText('availableCount', String(available).padStart(2, '0')); setText('totalUnits', String(total));
  setText('resourceSummary', `${available} AVAILABLE`);
}

function renderActivities() {
  activityLog.replaceChildren();
  for (const entry of state.activities.slice(0, 6)) {
    const tone = entry.tone === 'amber' ? 'amber-dot' : entry.tone === 'blue' ? 'blue-dot' : '';
    const row = make('div', 'activity-row'); row.append(make('time', '', entry.time), make('i', `activity-dot ${tone}`), make('p', '', entry.message)); activityLog.append(row);
  }
}

function renderMetrics() {
  const open = state.incidents.filter(item => !item.resolved);
  const critical = open.filter(item => item.severity === 3).length;
  const average = state.responseTimes.length ? Math.round(state.responseTimes.reduce((a, b) => a + b, 0) / state.responseTimes.length) : 0;
  setText('openCount', String(open.length).padStart(2, '0'));
  const criticalText = document.querySelector('#criticalCount'); criticalText.replaceChildren(make('b', '', `${critical} critical`), document.createTextNode(critical === 1 ? ' incident needs attention' : ' incidents need attention'));
  setText('averageResponse', average ? String(average).padStart(2, '0') : '—');
  setText('responseCaption', `${Math.min(6, state.responseTimes.length)} recent responses`);
  setText('blockedCount', String(state.blockedRoads.length).padStart(2, '0'));
  setText('routeCaption', state.blockedRoads.length ? 'Alternate routes recalculated' : 'No roads currently blocked');
  setText('trendAverage', average ? String(average).padStart(2, '0') : '—');
  drawChart(state.responseTimes.slice(-6));
}

function drawChart(values) {
  const svg = document.querySelector('#responseChart');
  const line = svg.querySelector('.chart-line'); const area = svg.querySelector('.chart-area'); const dots = svg.querySelector('g');
  if (!values.length) { line.setAttribute('d', ''); area.setAttribute('d', ''); dots.replaceChildren(); return; }
  const max = Math.max(...values, 10); const min = Math.min(...values, 0); const span = Math.max(1, max - min);
  const points = values.map((value, index) => ({ x: values.length === 1 ? 220 : index * 440 / (values.length - 1), y: 94 - ((value - min) / span) * 68 }));
  const path = points.map((point, index) => `${index ? 'L' : 'M'}${point.x} ${point.y}`).join(' ');
  line.setAttribute('d', path); area.setAttribute('d', `${path} L${points.at(-1).x} 108 L${points[0].x} 108 Z`);
  dots.replaceChildren(...points.map(point => { const circle = document.createElementNS('http://www.w3.org/2000/svg', 'circle'); circle.setAttribute('cx', point.x); circle.setAttribute('cy', point.y); circle.setAttribute('r', '4'); return circle; }));
}

function popupContent(title, detail) {
  const wrapper = document.createElement('div'); const heading = make('strong', '', title); const line = make('div', '', detail); wrapper.append(heading, line); return wrapper;
}
function addMapMarker(layer, point, className, letter, title, detail) {
  const markerIcon = L.divIcon({ className: 'beacon-marker-shell', html: `<span class="${className}">${letter}</span>`, iconSize: [30, 30], iconAnchor: [15, 15] });
  L.marker([point.lat, point.lon], { icon: markerIcon, title }).addTo(layer).bindPopup(popupContent(title, detail));
}
function initMap() {
  if (!window.L) {
    document.querySelector('#avadiMap').innerHTML = '<div class="map-unavailable">Map library did not load. Check your internet connection and refresh.</div>';
    return;
  }
  map = L.map('avadiMap', { scrollWheelZoom: false }).setView([13.1147, 80.1098], 14);
  L.tileLayer('https://tile.openstreetmap.org/{z}/{x}/{y}.png', {
    maxZoom: 19,
    attribution: '&copy; <a href="https://www.openstreetmap.org/copyright" target="_blank" rel="noopener">OpenStreetMap contributors</a>'
  }).addTo(map);
  mapIncidents = L.layerGroup().addTo(map); mapUnits = L.layerGroup().addTo(map); mapRoutes = L.layerGroup().addTo(map); mapBlocks = L.layerGroup().addTo(map);
  map.on('tileerror', () => document.querySelector('#mapNotice').hidden = false);
  setTimeout(() => map.invalidateSize(), 150);
}

function renderMap() {
  if (!map) return;
  mapIncidents.clearLayers(); mapUnits.clearLayers(); mapRoutes.clearLayers(); mapBlocks.clearLayers();
  for (const incident of state.incidents.filter(item => !item.resolved)) {
    const cls = incident.severity === 3 ? 'marker-critical' : incident.severity === 2 ? 'marker-high' : 'marker-moderate';
    addMapMarker(mapIncidents, incident, cls, '!', incident.type, `${incident.location} · ${incident.people} people · risk ${incident.score}`);
  }
  const routes = apiReady && Array.isArray(state.routes) ? state.routes : calculateLocalRoutes();
  for (const route of routes) {
    const coords = (route.path || []).map(area => areaLocations[area]).filter(Boolean).map(point => [point.lat, point.lon]);
    if (coords.length > 1) L.polyline(coords, { color: '#26825f', weight: 4, opacity: .78, dashArray: '7 6' }).addTo(mapRoutes);
  }
  const resourceBases = { ambulance: 'Avadi Railway Station', fire: 'HVF Estate', boat: 'Paruthipattu Lake', medical: 'Avadi Town Centre' };
  for (const resource of state.resources) {
    const origin = areaLocations[resourceBases[resource.key]];
    for (let index = 0; index < Math.min(resource.available, 3); index++) {
      const point = { lat: origin.lat + index * .0015, lon: origin.lon + index * .0013 };
      addMapMarker(mapUnits, point, 'marker-unit', resource.icon, resource.name, `${resource.available} available · shown near ${resourceBases[resource.key]}`);
    }
  }
  const blockLine = [[13.1182, 80.1016], [13.1147, 80.1098]];
  for (const road of state.blockedRoads) L.polyline(blockLine, { color: '#cf554e', weight: 6, opacity: .9, dashArray: '8 8' }).addTo(mapBlocks).bindPopup(popupContent(road.name, 'Blocked in this demo · alternate response routes recalculated'));
}

function shortestAvadiPath(from, to, blocked) {
  const distances = new Map(Object.keys(areaLocations).map(area => [area, Infinity]));
  const previous = new Map(); const pending = new Set(distances.keys());
  if (!distances.has(from) || !distances.has(to)) return [];
  distances.set(from, 0);
  while (pending.size) {
    let current = null; let best = Infinity;
    for (const area of pending) if (distances.get(area) < best) { best = distances.get(area); current = area; }
    if (current === null || best === Infinity || current === to) break;
    pending.delete(current);
    for (const [a, b, cost] of avadiRoads) {
      if (blocked && ((a === 'Avadi Railway Station' && b === 'Avadi Town Centre') || (b === 'Avadi Railway Station' && a === 'Avadi Town Centre'))) continue;
      const next = a === current ? b : b === current ? a : null;
      if (next && pending.has(next) && best + cost < distances.get(next)) { distances.set(next, best + cost); previous.set(next, current); }
    }
  }
  if (!Number.isFinite(distances.get(to))) return [];
  const path = [to]; while (path[0] !== from) { const parent = previous.get(path[0]); if (!parent) return []; path.unshift(parent); }
  return path;
}
function calculateLocalRoutes() {
  const resourceBases = { ambulance: 'Avadi Railway Station', fire: 'HVF Estate', boat: 'Paruthipattu Lake', medical: 'Avadi Town Centre' };
  return state.incidents.filter(item => !item.resolved && item.assignedUnit).map(item => ({
    incidentId: item.id,
    path: shortestAvadiPath(resourceBases[item.resourceKey] || 'Avadi Town Centre', item.location, state.blockedRoads.length > 0)
  }));
}

function render() {
  renderMetrics(); renderIncidents(); renderResources(); renderActivities(); renderMap();
  document.querySelector('#toggleBlock').textContent = state.blockedRoads.length ? '✓ Reopen Avadi Main Road' : '＋ Mark Avadi Main Road blocked';
}
function appendActivity(message, tone = '') {
  state.activities.unshift({ time: timeNow(), message, tone }); state.activities = state.activities.slice(0, 12);
}
function targetResource(type) {
  const normalized = type.toLowerCase();
  if (normalized.includes('flood')) return 'boat';
  if (normalized.includes('fire')) return 'fire';
  if (normalized.includes('earthquake')) return 'ambulance';
  if (normalized.includes('medical')) return 'medical';
  return 'ambulance';
}
function makeLocalIncident(input) {
  const point = areaLocations[input.location] || areaLocations['Avadi Town Centre'];
  const resourceKey = targetResource(input.type); const resource = state.resources.find(item => item.key === resourceKey);
  const severity = Number(input.severity); const people = Number(input.people);
  const score = Math.min(99, severity * 21 + Math.min(people, 40) + 5);
  let assignedUnit = '';
  if (resource?.available > 0) { resource.available--; assignedUnit = `${resource.name.replace(/s$/, '')} ${String(resource.total - resource.available).padStart(2, '0')}`; }
  return { id: `INC-${state.nextId++}`, type: input.type, location: input.location, people, severity, score, lat: point.lat, lon: point.lon, resolved: false, resourceKey: assignedUnit ? resourceKey : '', assignedUnit };
}
function applyLocalIncident(input) {
  const incident = makeLocalIncident(input); state.incidents.unshift(incident);
  appendActivity(incident.assignedUnit ? `${incident.assignedUnit} dispatched to ${incident.location} · risk ${incident.score}` : `Incident at ${incident.location} queued · no suitable unit available`, incident.assignedUnit ? '' : 'amber');
  saveLocal(); render(); return incident;
}
async function postAction(path, payload, fallback) {
  if (apiReady) {
    try {
      const response = await fetch(path, { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(payload) });
      if (!response.ok) throw new Error(`Server returned ${response.status}`);
      const result = await response.json();
      state = result.state || result;
      render(); return result;
    } catch (error) { announce(`Could not update server data: ${error.message}`); return null; }
  }
  const result = fallback(); render(); return result;
}
async function initialize() {
  try {
    if (!['localhost', '127.0.0.1'].includes(location.hostname)) throw new Error('Static hosting uses local browser state');
    const response = await fetch('/api/state', { cache: 'no-store' });
    if (response.ok) {
      const remote = await response.json();
      if (Array.isArray(remote.incidents) && Array.isArray(remote.resources) && Array.isArray(remote.activities) && Array.isArray(remote.blockedRoads)) { state = remote; apiReady = true; }
    }
  } catch { /* GitHub Pages uses a persistent browser-local demo. */ }
  if (!state) state = getLocalState();
  if (!state.version) state.version = 2;
  initMap(); render();
}

document.querySelector('#report').addEventListener('click', () => dialog.showModal());
document.querySelector('#closeDialog').addEventListener('click', () => dialog.close());
document.querySelector('#cancelDialog').addEventListener('click', () => dialog.close());
dialog.addEventListener('click', event => { if (event.target === dialog) dialog.close(); });
form.addEventListener('submit', async event => {
  event.preventDefault();
  const incident = {
    type: document.querySelector('#type').value,
    location: document.querySelector('#location').value,
    people: Number(document.querySelector('#people').value),
    severity: Number(document.querySelector('#severityInput').value)
  };
  const selectedArea = document.querySelector('#location').selectedOptions[0];
  incident.lat = Number(selectedArea.dataset.lat); incident.lon = Number(selectedArea.dataset.lon);
  if (!incident.location || incident.people < 1) return;
  const result = await postAction('/api/incidents', incident, () => applyLocalIncident(incident));
  if (!result && apiReady) return;
  dialog.close(); form.reset(); announce('Incident saved. Queue, map, and resource counts are updated.');
});
document.querySelector('#simulate').addEventListener('click', async () => {
  const choices = ['Flash flood', 'Structure fire', 'Earthquake damage', 'Road collision', 'Medical assistance'];
  const areas = Object.keys(areaLocations);
  const result = await postAction('/api/simulate', {}, () => {
    const type = choices[state.simulationStep % choices.length]; const location = areas[(state.simulationStep + 2) % areas.length];
    state.simulationStep++; return applyLocalIncident({ type, location, people: 3 + ((state.nextId * 7) % 24), severity: 1 + (state.simulationStep % 3) });
  });
  if (!result && apiReady) return;
  announce('Simulation added an incident. Live counts and map updated.');
});
incidentList.addEventListener('click', async event => {
  const button = event.target.closest('[data-resolve]'); if (!button) return;
  const id = button.dataset.resolve;
  const result = await postAction('/api/incidents/resolve', { id }, () => {
    const incident = state.incidents.find(item => item.id === id && !item.resolved); if (!incident) return null;
    incident.resolved = true;
    if (incident.resourceKey) { const resource = state.resources.find(item => item.key === incident.resourceKey); if (resource) resource.available = Math.min(resource.total, resource.available + 1); }
    const responseMinutes = Math.max(3, Math.round(4 + (100 - incident.score) / 16)); if (incident.assignedUnit) { state.responseTimes.push(responseMinutes); state.responseTimes = state.responseTimes.slice(-12); }
    appendActivity(`${incident.type} at ${incident.location} marked resolved · ${responseMinutes} min response`); saveLocal(); return { resolved: true };
  });
  if (!result && apiReady) return; announce('Incident resolved. One unit is released and all dashboard values are updated.');
});
document.querySelector('#toggleBlock').addEventListener('click', async () => {
  const result = await postAction('/api/roads/block', {}, () => {
    if (state.blockedRoads.length) state.blockedRoads = [];
    else state.blockedRoads.push({ id: 'avadi-main', name: 'Avadi Main Road' });
    appendActivity(state.blockedRoads.length ? 'Avadi Main Road blocked · alternate routes recalculated' : 'Avadi Main Road reopened · routes updated', 'amber'); saveLocal();
    return { blocked: state.blockedRoads.length > 0 };
  });
  if (!result && apiReady) return;
  document.querySelector('#toggleBlock').textContent = state.blockedRoads.length ? '✓ Reopen Avadi Main Road' : '＋ Mark Avadi Main Road blocked';
  announce(state.blockedRoads.length ? 'Road marked blocked. Route and map updated.' : 'Road reopened. Route and map updated.');
});
document.querySelector('#sortQueue').addEventListener('click', () => {
  state.incidents.sort((a, b) => b.score - a.score); saveLocal(); renderIncidents(); announce('Priority queue sorted by risk score.');
});
initialize();

