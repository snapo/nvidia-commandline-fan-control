# nvidia-fancontrol

A zero-dependency C command-line tool to set NVIDIA GPU fan speed on Linux.  
No X server, no Python, no `-dev` packages required.

## What it does

- Sets the fan speed of one or all NVIDIA GPUs to a fixed percentage.
- Works on **headless servers** without a graphical environment.
- Talks directly to the NVIDIA driver using the NVML (NVIDIA Management Library) ABI.
- Loads the library at runtime – no compile‑time dependency on NVIDIA headers.
- Exits immediately after applying the setting (your driver remembers it).

## Commands

```bash
nvidia-fancontrol --gpu <index> --speed <percent>
nvidia-fancontrol --speed <percent>          (all GPUs)
nvidia-fancontrol --help
```

## Example Commands

```bash
sudo ./nvidia-fancontrol --gpu 0 --speed 80
```
Sets the GPU 0 fan to 80% speed.

```bash
sudo ./nvidia-fancontrol --gpu 0 --speed 80 --persist
```
Sets the GPU 0 fan to 80% but in theory should persist across reboots.

```bash
sudo ./nvidia-fancontrol --speed 70
```
Sets the fan speed of **all** NVIDIA GPUs to 70%.

```bash
nvidia-fancontrol --help
```
Get list of available commands.

## How it works

`nvidia-fancontrol` uses `dlopen()` to load `libnvidia-ml.so.1` and `dlsym()` to resolve the necessary NVML functions. It enables manual fan control and then sets the target speed for fan index 0 (the primary fan on almost all GPUs). After a brief moment, the program exits; most modern drivers keep the fan at the last manual setting until the system is rebooted or another tool changes it.

## Files in this repository

- `nvidia-fancontrol.c` – the entire source code
- `README.md` – this file

## Compilation

```bash
gcc -o nvidia-fancontrol nvidia-fancontrol.c -ldl
```
```
