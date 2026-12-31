# unity_platformer

Imports the Unity project in `UnityProject/`, builds its scripts and plays the level with a bot. Run it with `run.sh`
(headless, needs a mono editor and a .NET 10 SDK, see `../unity_animator_cs/README.md`).

Run headless. Windowed under `xvfb-run` the game also starts and exits normally, but two ScrollRect rows of its report
can fail ("dragging up with the mouse scrolls down", "after the release inertia keeps the content moving") and the exit
code is then 1: those rows feed mouse events and the X server's own pointer interferes. They are expected to fail
windowed only.
