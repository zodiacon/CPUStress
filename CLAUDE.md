# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this is

CPU Stress is a Windows GUI tool that loads CPUs by spawning worker threads whose activity level (None/Low/Medium/Busy/Maximum) is adjustable at runtime. It also exposes per-thread/per-process tuning of priority, affinity, ideal CPU, and CPU sets, plus system information dialogs. Native C++ on the ATL/WTL framework.

## Build & run

- Open `CPUStress.sln` in Visual Studio 2022 (the project targets platform toolset **v145**), or build from a Developer prompt:
  - `msbuild CPUStress.sln /p:Configuration=Release /p:Platform=x64`
- Platforms: `x64` and `Win32` (x86). Configurations: `Debug`, `Release`, and `ReleaseSigned` (Release plus Authenticode signing — needs a signing cert, so use plain `Release` for normal work).
- **Submodule required:** `WTLHelper` is a git submodule referenced as a `ProjectReference` (`..\WTLHelper\WTLHelper\WTLHelper.vcxproj`) and the build fails without it. After cloning run `git submodule update --init --recursive`.
- **NuGet packages** (restored into `packages/`, committed here): WTL `10.0.9163` (the WTL/ATL UI framework) and Microsoft.Windows.ImplementationLibrary / WIL `1.0.190716.2` (used for `wil::unique_handle` RAII wrappers).
- **Tests** (`CPUStress.Tests`, Catch2): a separate console project that compiles the non-UI sources (`Thread`, `ThreadManager`, `CpuTopology`) directly and includes `Settings.h`. Catch2 comes from vcpkg manifest mode (`CPUStress.Tests/vcpkg.json`), restored on build by the vcpkg bundled with Visual Studio — no setup needed. Build and run: `msbuild CPUStress.Tests\CPUStress.Tests.vcxproj /p:Configuration=Release /p:Platform=x64` then `CPUStress.Tests\x64\Release\CPUStress.Tests.exe` (Catch2 filters work, e.g. `"[settings]"`). Notes: the production .cpp files stay exception-free while the test files use exceptions (Catch2 needs them), and `TestCommon.h` stands in for `pch.h`; settings tests redirect `Settings::RegPath` to a scratch key so real settings are never touched. Anything that needs a window (views, dialogs, `CMainFrame`) is not covered.
- There is no linter or CI; UI behaviour is verified manually by running the app.
- **Exceptions are disabled** (`_HAS_EXCEPTIONS 0` in `pch.h`). Do not introduce code that throws or relies on `try`/`catch`; use return codes.

## Architecture

The app is single-process: the worker threads it stresses run *inside* CPUStress.exe itself.

- **`Thread` (`Thread.cpp/.h`)** — the core model object, an owned/RAII wrapper over a Windows thread.
  - User-created threads run `DoWork()`, an infinite loop that busy-spins for a fraction of each ~100 ms window proportional to `ActivityLevel` (Maximum = never sleeps). It also self-measures CPU consumption via `GetThreadTimes`. Activity level is an `atomic` so the UI thread can change load live.
  - Thread metadata accessors (affinity, priority, ideal CPU, stack limits, TEB, CPU sets) wrap Win32 calls; the ones with no public Win32 form go through native NT APIs declared in **`NtDll.h`** (`NtQueryInformationThread`, `THREAD_BASIC_INFORMATION`, etc., under namespace `NT`).
  - `Thread::GetCPUCount()` uses `ALL_PROCESSOR_GROUPS`; CPU indices are encoded as `group * 64 + number`, which matters for any affinity/CPU-set math.
- **`ThreadManager` (`ThreadManager.cpp/.h`)** — owns two `vector<shared_ptr<Thread>>`: all threads in the process (`EnumThreads`) and only the user-created stress threads. `AddNewThread` / `RemoveThread` manage the user set.
- **`CView` (`View.cpp/.h`)** — the main UI: a virtual (owner-data) list view subclass that renders one row per thread and refreshes on a `WM_TIMER`. Owns the `ThreadManager`. All thread/process actions (set activity, priority, affinity, create/kill threads, selection commands) are command handlers in its `ALT_MSG_MAP(2)`, which `CMainFrame` chains into via `CHAIN_MSG_MAP_ALT_MEMBER(m_view, 2)`. `CCustomDraw` colors rows by activity level. `m_ShowAllThreads` toggles between all process threads and only user threads.
- **`CMainFrame` (`MainFrm.cpp/.h`)** — frame window: command bar, toolbar, multi-pane status bar, and menu-level commands (CPU sets dialogs, system info, always-on-top, launch another instance). Implements **`IMainFrame`** (`IMainFrame.h`), a tiny interface the view uses to call back into the frame for context menus and status text without a hard dependency.
- **Dialogs** — `AffinityDlg`, `CPUSetsDlg`, `SysInfoDlg`, `AboutDlg`, `RenameDlg`: standalone WTL dialogs for the corresponding features.
- **`VirtualListView.h`** — a reusable WTL mixin (`CVirtualListView<T>`) providing sorting (`SortInfo`/`DoSort`) and virtual-list plumbing; `CView` derives from it. Similar reusable WTL helpers come from the `WTLHelper` submodule.

- **Workload types** — `WorkloadType` (Spin/Integer/Float/AVX2/Memory) is per `Thread`, run in chunks by `RunChunk`; AVX2 is gated by `IsWorkloadSupported`, Memory uses a 64 MB random read-modify-write buffer. Selectable from the Thread > Workload menu, the context menu and the toolbar dropdown (`ID_WORKLOAD_MENU`, built in `CMainFrame::OnToolBarDropDown`). Each user thread also keeps a short CPU% history ring for the History sparkline column, and a name (`SetThreadDescription`, F2 / `CRenameDlg`).
- **Topology & telemetry** — `CpuTopology` (singleton) describes each logical CPU (group, core, efficiency class, P/E type, NUMA); `View` "Run On" P/E/Any uses CPU sets from it. `Telemetry` reads frequency, temperature, power and performance limit via PDH counters; anything unavailable is negative. `CCPUGraphView` (below the list in a `CHorSplitterWindow`) draws per-CPU history from `NtQuerySystemInformation` plus the telemetry strip.
- **Tray** — with the "Minimize to Tray" option, `WM_SYSCOMMAND`/`SC_MINIMIZE` hides the frame and adds a notify icon (`WM_APP_TRAY`; tooltip refreshed by a timer; re-added on `TaskbarCreated`). "Always on Top" is also in the system menu (`SC_ALWAYSONTOP`); topmost is applied via `WM_APP_APPLY_TOPMOST` because it doesn't stick before the window is shown.
- **Settings & dark mode** — `Settings.h` persists `DarkMode` and `Font` (LOGFONT) under HKCU via `RegGetValue`/`RegSetKeyValue`; with no stored value, dark mode follows the system theme (`WTLHelper::IsSystemInDarkMode`). `CPUStress.cpp` calls `WTLHelper::InitDarkMode` at startup, then `dmlib_hook::fixDarkScrollBar()` (a process-global IAT patch) — it must run after `InitDarkMode` and before any window is created. `CMainFrame::SetDarkMode` / `OnOptionsFont` apply runtime changes. `Settings.h` also persists the window placement (`WINDOWPLACEMENT`, work-area coordinates), splitter ratio, list column widths/order (`View::SaveColumns`, widths stored in default-font units; ignored if the column count changes — so adding a column resets layouts), and flags such as ShowAllThreads, AlwaysOnTop, ToolbarVisible, StatusBarVisible, CPUGraphs and MinimizeToTray. Dark-mode plumbing lives in the `WTLHelper` submodule.

## Conventions

- WTL/ATL message maps drive all event handling. New UI actions = a resource ID in `resource.h` / `CPUStress.rc`, plus a `COMMAND_ID_HANDLER` (or range handler) in the relevant `BEGIN_MSG_MAP`/`ALT_MSG_MAP` and its `On...` method.
- Threads are shared via `std::shared_ptr<Thread>`; `Thread` is non-copyable in spirit (holds `wil::unique_handle`s). Pass shared pointers, not raw `Thread*`, when ownership crosses the manager boundary.
- `pch.h` is the precompiled header and sets `WINVER`/`_WIN32_WINNT` and pulls in ATL/WTL/WIL — add common includes there.
