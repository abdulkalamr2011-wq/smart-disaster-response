# Smart Disaster Response

An accessible, responsive dashboard for the capstone project **Smart Disaster Response and Emergency Resource Allocation System**. The map is centered on Avadi, Tamil Nadu, and uses OpenStreetMap street tiles. Demo incident locations are approximate points around Avadi landmarks, not exact addresses.

## Live dashboard behavior

- Report an incident at an Avadi area. Its risk score is calculated, an available suitable unit is assigned, and the map, priority queue, activity feed, resource counts, and response trend update together.
- Run simulation to add a new sample event.
- Resolve an incident to release its assigned unit and update the response trend.
- Mark Avadi Main Road blocked to redraw Dijkstra routes around the closure; reopen it to restore the normal routes.
- GitHub Pages saves demo changes in the current browser. The local C++ server keeps them in memory until it is stopped.

## Run the C++ version in VS Code

Incident scoring, dispatch, resource availability, simulated events, and route calculations run in C++. HTML, CSS, and a small JavaScript file provide the browser interface.

1. Install [VS Code](https://code.visualstudio.com/), the **C/C++** extension, and MSYS2 GCC. Install MSYS2 from [msys2.org](https://www.msys2.org/) and add `C:\msys64\ucrt64\bin` to Windows Path.
2. Open this folder in VS Code.
3. Choose **Terminal → Run Task… → Run Beacon**. Or in a new PowerShell terminal, run:

   ```powershell
   $env:Path = "C:\msys64\ucrt64\bin;$env:Path"
   g++ -std=c++17 -O2 -pthread main.cpp -o beacon.exe -lws2_32
   .\beacon.exe
   ```

4. Open [http://127.0.0.1:8080](http://127.0.0.1:8080) and leave the server terminal running.

## Map and demo limits

Map tiles require an internet connection and show OpenStreetMap attribution in the map corner. The OSM standard tile service is best-effort and must be used under its [tile usage policy](https://operations.osmfoundation.org/policies/tiles/). GitHub Pages serves the browser demo only; it cannot run the C++ server. The score and response times are classroom simulations, not validated emergency triage or live dispatch. Do not use this project to coordinate a real emergency.

## Files

- `main.cpp` — C++17 local HTTP server, OOP incident/resource classes, resource assignment, risk scoring, and Dijkstra routing for Avadi demo roads.
- `index.html` — semantic dashboard and accessible incident form.
- `styles.css` — responsive styles, keyboard focus states, and reduced-motion support.
- `app.js` — live UI state, Leaflet/OpenStreetMap map, and browser-local Pages demo behavior.
- `.vscode/tasks.json` — VS Code build and run tasks for the default MSYS2 UCRT64 install.

