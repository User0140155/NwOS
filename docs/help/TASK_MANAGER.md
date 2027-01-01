# Task Manager and `taskkill`

The Processes page lists NwOS desktop tasks first, built-in desktop windows when open, and a kernel-service inventory. The kernel-service entries describe subsystems of NwOS's monolithic kernel; they are not separate scheduler processes and cannot be terminated as independent tasks.

Process names are canonicalized into a single token (for example, `NwOS Prompt` becomes `nwosprompt`). The command syntax is:

```text
taskkill <process>
taskkill -n <process>
sudo taskkill -n <process>
```

The first form sends a task-local Ctrl+C request and allows a 1.5-second grace period before the desktop reclaims an unresponsive task. `-n` force-terminates a managed desktop task. `NwOSPrompt` is protected and requires `sudo` plus `-n`; when a task terminates itself, the VM is asked to unwind before its memory and stack are reclaimed. Kernel services such as `kernel`, `memorymanager`, or `network` are not independently terminable processes, even as root.

Metric definitions:

- **CPU%** is the share of sampled desktop-task CPU cycles over the previous sample window.
- **RAM%** is the task's tracked memory allocation divided by total physical memory.
- **DiskIO%** is the task's share of observed disk bytes transferred by the disk driver during the sample window. It is not the device's busy-time percentage.
- **GPU%** is shown as `--` because the current display drivers expose no per-process GPU scheduler or utilization counters.

The Performance page reports the CPU brand string, detected PCI display adapter (or PCI vendor/device ID), RAM capacity, and DDR generation when firmware exposes it through SMBIOS. GPU utilization remains unavailable until the display driver reports hardware counters.
