# ✈️ SkyPort 3D — Airport Simulation
## Project Overview

SkyPort 3D is an interactive 3D airport simulation developed as an academic computer graphics project using C++, OpenGL and the Win32 API. It recreates a coastal airport with aircraft, runways, taxiways, passenger terminals, immigration facilities, road traffic and a surrounding city.

Users can manage four aircraft individually, initiate departures and arrivals, control aircraft speed, explore the airport through different camera views and change environmental conditions. Manual flight control is enabled by default, with an optional automatic traffic mode.

## Key Features

- **Interactive flight operations:** boarding, taxiing, runway lineup, takeoff, climbing, landing and deboarding.
- **Four selectable aircraft:** BG-101, SQ-309, EK-582 and QR-774.
- **Runway management:** runway availability checks, taxiway obstruction checks, selectable landing exits and manual ground holding in supported flight states.
- **Passenger animation:** boarding stairs, walking passengers, luggage, immigration queues, service desks and waiting areas.
- **Detailed 3D environment:** airport terminal, control tower, runway markings, lights, parking areas, city buildings, roads, mountains, trees, coastline and ships.
- **Dynamic surroundings:** moving vehicles, boats, clouds, radar and animated water effects.
- **Weather and lighting:** day/night modes, clear weather, rain, fog and combined rain with fog.
- **Camera controls:** orbit, zoom, aircraft following, gate close-up and immigration interior views.
- **Sound effects:** procedurally generated aircraft engine and rain sounds using Windows multimedia audio.
- **Live HUD:** selected flight, flight status, simulated altitude and speed, runway availability, weather and sound settings.

## Technologies Used

| Technology | Purpose |
| --- | --- |
| C++ | Simulation logic, data structures and animation |
| OpenGL | 3D rendering, lighting, textures and transformations |
| GLU | Perspective projection and geometric primitives |
| Win32 API | Window creation, input events and OpenGL context management |
| Windows Multimedia API (WinMM) | Continuous sound generation and playback |
| Code::Blocks | Project development and compilation |

## Computer Graphics Concepts

The project demonstrates 3D geometric modeling, translation, rotation, scaling, perspective projection, depth testing, lighting, material emission, procedural texture mapping, alpha blending, fog, animation and double buffering. OpenGL display lists are used to cache static airport scenery for day and night rendering.

## How It Works

A finite-state machine controls each aircraft's progression through its flight cycle:

```mermaid
flowchart TD
    A[Parked at Gate] --> B[Boarding]
    B --> C[Taxi to Runway]
    C --> D[Runway Lineup]
    D --> E[Takeoff Roll]
    E --> F[Climb]
    F --> G[In Air]
    G --> H[Approach]
    H --> I[Touchdown]
    I --> J[Taxi to Gate]
    J --> K[Deboarding]
    K --> A
```

The simulation updates aircraft states, passengers and environmental animations, then renders the scene. Runway and obstruction checks coordinate aircraft movements using simplified rules.

## Keyboard and Mouse Controls

| Control | Action |
| --- | --- |
| `1`, `2`, `3`, `4` | Select an aircraft |
| `T` | Begin boarding and departure for a parked aircraft |
| `L` | Begin landing for an airborne aircraft when the runway is clear |
| `E` | Switch selected landing exit (C / D) |
| `H` | Toggle aircraft hold/release in supported ground states |
| `+` / `-` | Increase/decrease selected aircraft speed |
| `0` | Reset selected aircraft speed to automatic speed |
| `A` | Toggle automatic traffic |
| `G` | Gate close-up camera |
| `V` | Immigration interior camera |
| `F` | Toggle aircraft follow camera |
| `N` | Toggle day/night |
| `R` | Cycle clear, rain, fog and rain + fog |
| `M` | Toggle sound |
| `I` | Show/hide HUD |
| `Space` | Pause/resume simulation |
| Arrow keys | Rotate camera |
| `W` / `S` | Zoom in/out |
| Left mouse click | Select an aircraft |
| Right mouse drag | Orbit camera |
| Mouse wheel | Zoom in/out |

## Installation and Setup

### Requirements

- Windows operating system
- Code::Blocks with a configured MinGW/GCC C++ toolchain, or another compatible Windows C++ compiler
- OpenGL and GLU headers and libraries supplied by a compatible toolchain
- Win32 and Windows multimedia libraries

### Run using Code::Blocks

1. Clone the repository or download it as a ZIP file from GitHub.

   ```bash
   git clone https://github.com/U-2003/SkyPort-3D-Airport-Simulation.git
   ```

2. Open `SkyPort3D.cbp` in Code::Blocks.
3. Ensure a C++ compiler is configured. If linker errors occur, open **Project > Build options > Linker settings** and check the required libraries: `opengl32`, `glu32`, `winmm`, `gdi32` and `user32`.
4. Choose **Build and run** (F9).
5. Use the keyboard and mouse controls to explore the airport.

### Alternative: MinGW command line

With a Windows MinGW toolchain on PATH, run the following in the project directory:

```cmd
g++ main.cpp -o SkyPort3D.exe -mwindows -lopengl32 -lglu32 -lwinmm -lgdi32 -luser32
SkyPort3D.exe
```

The code generates its own textures and audio; no separate texture or sound files are required by the supplied source.

## Quick Demo

1. Select aircraft `1` or `2` and press `T` to start boarding and departure.
2. Select aircraft `3` or `4`, which start in the air, and press `L` when the runway is available.
3. Press `G` to observe the selected aircraft up close or `V` to explore immigration.
4. Press `N` and `R` to demonstrate lighting and weather effects.
5. Press `A` to let the automatic traffic mode manage departures and arrivals.

## Repository Structure

```text
SkyPort-3D-Airport-Simulation/
├── main.cpp       # Simulation and rendering source code
├── SkyPort3D.cbp  # Code::Blocks project configuration
└── README.md     # Documentation
```

## Educational Scope and Limitations

This project was developed to demonstrate interactive computer graphics, animation, event handling and state-based simulation. Aircraft motion, displayed speed and altitude, passenger operations and traffic rules are simplified for visualization. It is not intended for real-world flight training or air traffic control. The current implementation is Windows-specific and uses legacy OpenGL.

## Future Improvements

- More detailed aircraft models and terminal interiors
- Expanded flight routes and scheduling
- Improved aircraft physics and ground traffic coordination
- Additional camera views and interactive airport facilities
- Modern OpenGL rendering and performance optimization

---

**SkyPort 3D v3.2** — An interactive computer graphics project that brings an airport environment to life.
