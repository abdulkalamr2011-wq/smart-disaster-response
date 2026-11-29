# Smart Disaster Response

An accessible, responsive dashboard for the capstone project **Smart Disaster Response and Emergency Resource Allocation System**. It presents simulated incidents, a risk-ranked queue, response resources, a map, and activity updates.

## Run the full demo locally in VS Code

The incident scoring, priority ordering, simulation endpoint, and blocked-road route recalculation are implemented in C++. HTML, CSS, and a small JavaScript file provide the browser interface.

1. Install [VS Code](https://code.visualstudio.com/), the **C/C++** extension, and the Windows C++ compiler. This project uses MSYS2 UCRT64 GCC; install it from [MSYS2](https://www.msys2.org/) and add `C:\msys64\ucrt64\bin` to Windows Path.
2. Open this folder in VS Code and open a new terminal.
3. Build and start the server using **Terminal → Run Task… → Run Beacon**. Or run:

   ```powershell
   $env:Path = "C:\msys64\ucrt64\bin;$env:Path"
   g++ -std=c++17 -O2 -pthread main.cpp -o beacon.exe -lws2_32
   .\beacon.exe
   ```

4. Visit [http://127.0.0.1:8080](http://127.0.0.1:8080). Keep the terminal open while using the app.

## GitHub Pages

The Pages site serves the frontend as a static demo. On Pages, interactions use browser-local simulated data because GitHub Pages cannot run the C++ server. To use the C++ API, run Beacon locally as described above.

## Project files

- `main.cpp` — C++17 local HTTP server, incident classes, risk scoring, priority ordering, simulation endpoints, and Dijkstra route recalculation.
- `index.html` — semantic dashboard structure and accessible report form.
- `styles.css` — responsive interface, keyboard focus states, and reduced-motion support.
- `app.js` — interface controls and connection to the local C++ API, with a static demo fallback.
- `.vscode/tasks.json` — VS Code build and run tasks for the default MSYS2 UCRT64 installation.

This is a classroom simulation with illustrative incidents, locations, resource counts, and routes. It does not connect to emergency services, live maps, GPS, or dispatch systems and must not be used to coordinate a real emergency. The risk score is a simple classroom heuristic, not a validated triage model.

