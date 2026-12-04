# arqsim: ARQ performance lab over UDP with a modulation-aware channel

[![ci](https://github.com/Gestusition/arqsim/actions/workflows/ci.yml/badge.svg)](https://github.com/Gestusition/arqsim/actions/workflows/ci.yml)
[![release](https://github.com/Gestusition/arqsim/actions/workflows/release.yml/badge.svg)](https://github.com/Gestusition/arqsim/actions/workflows/release.yml)
![platforms](https://img.shields.io/badge/platforms-Windows%20%7C%20Linux%20%7C%20macOS-blue)

`arqsim` is a C++17 command-line tool for experimental performance analysis of reliable data transfer.
It compares **Stop-and-Wait**, **Go-Back-N** and **Selective Repeat** ARQ running over real UDP sockets.
A channel emulator sits between sender and receiver and imposes:

* packet loss, either independent (Bernoulli) or bursty (Gilbert–Elliott), set separately for DATA and ACK traffic
* a finite link rate `R` (serialisation `L/R` plus FIFO queueing), propagation delay `RTT/2` and optional jitter
* a **physical layer**: every frame is modulated with **BPSK, QPSK, 16-QAM or 64-QAM**, passed through an AWGN channel at a chosen SNR and demodulated. The resulting bit errors are caught by a per-packet CRC-32.
* **Adaptive modulation (AMC)**, which picks the scheme with the highest expected goodput for the current SNR

The protocols, sockets, channel emulation, checksums, statistics, HTML and CSV reports, SVG figures, and conclusions are implemented in C++.
No scripts are used for the experiments or the analysis, as the proposal requires. The `run` / `run.ps1` launchers only call `arqsim` commands in order.

> Course project: *Experimental Performance Analysis of Stop-and-Wait and Go-Back-N ARQ over UDP under Controlled Packet Loss and Delay*, extended with additional modulation and protocol modules.

---

## What was added beyond the proposal

| Area | Proposal | Final project |
|------|----------|---------------|
| Protocols | SW, GBN | SW, GBN, **Selective Repeat**, optional **NAK** fast retransmission |
| Channel | Bernoulli loss, delay | + **link rate R** (makes eq. 1/2 testable), **Gilbert–Elliott burst loss**, jitter |
| Physical layer | – | **BPSK / QPSK / 16-QAM / 64-QAM over AWGN**, bit-level simulation, Gray mapping, **AMC** |
| Error detection | file checksum | **CRC-32 per packet** + **SHA-256** per file |
| Timeout | fixed 2×RTT | fixed 2×RTT **and adaptive RFC 6298** (Jacobson/Karels, Karn, back-off) |
| Statistics | 5 runs | mean, std, **95 % Student-t confidence intervals** |
| Validation | – | **measured vs theoretical utilisation**, Monte-Carlo **BER vs closed-form BER**, unit + end-to-end tests |
| Output | CSV | CSV, SVG figures, terminal tables, and an **HTML image comparison with packet-loss overlays** |

---

## Build

Requirements: a C++17 compiler (GCC ≥ 9, Clang ≥ 10 or MSVC 2019+) and CMake ≥ 3.16.

```bash
cmake -S . -B build -G Ninja        # or omit -G to use the default generator
cmake --build build
ctest --test-dir build              # unit + end-to-end tests
```

| Platform | Install the toolchain |
|----------|-----------------------|
| Windows | MSYS2 UCRT64: `mingw-w64-ucrt-x86_64-gcc`, `-cmake`, `-ninja` (or Visual Studio 2019+ with CMake) |
| Debian / Ubuntu | `sudo apt install build-essential cmake ninja-build` |
| Fedora | `sudo dnf install gcc-c++ cmake ninja-build` |
| macOS | `xcode-select --install && brew install cmake ninja` |

The produced `build/arqsim.exe` is statically linked.

The GitHub release archives include the executable and the demo image. From the extracted directory, run `.\arqsim.exe compare --loss 17` on Windows or `./arqsim compare --loss 17` on Linux and macOS.

## Run the demo or the full study

On Windows, `.\run.cmd` and `.\run.cmd -Preset quick` select the same workflow. On Linux and macOS, `./run` and `./run --preset quick` do the same.

```powershell
.\run.cmd -Preset quick -Loss 17
.\run.cmd -Preset all
.\run.cmd -NoSweep
```

```bash
./run --preset quick --loss 17
./run --preset all
./run --no-sweep
```

All three options build the project, run the tests, and transfer the image once with each of the two selected protocols.

| Option | Experiments after the image transfer | Terminal loss setting | Conclusion |
|--------|--------------------------------------|-----------------------|------------|
| `quick` (default) | **18 short runs** using 3 protocols, 2 RTTs (10 and 50 ms), and 3 repetitions | Image transfers and all 18 runs | `BEST IN THIS RUN` |
| `all` | **1,025 runs** across `proposal`, `protocols`, `modulation`, `rto`, `burst`, and `nak` | Image transfers. Each study uses its own loss matrix. | `BEST OVERALL` |
| `--no-sweep` / `-NoSweep` | None | Image transfers | Comparison in the HTML report and terminal |

The `quick` demo targets 90 seconds including the build and tests. At 17% loss, the command took 45 seconds on Ubuntu, 68 seconds on macOS, and 69 seconds on Windows in the recorded CI run. The full study runs for several minutes. [CI run and artifacts](https://github.com/Gestusition/arqsim/actions/runs/47368569773)

`./run` works in Git Bash on Windows and delegates to `run.ps1`. PowerShell 7 on Linux and macOS delegates to `./run`. On Windows, `run.cmd` launches the PowerShell script.

### Choose the packet-loss rate

The [code default](src/config.hpp) is `kPacketLoss = 0.05` (5%). Use `-Loss` on Windows or `--loss` on Linux and macOS to override it. `17`, `17%`, and `0.17` all select a 17% loss probability for DATA and ACK packets. `0` disables packet loss. Use a `%` suffix for percentages below 1%, such as `0.5%`.

### Read the image comparison

After a successful run, the launcher opens `out/comparison/report.html` in your default browser. Use `-NoOpen` on Windows or `--no-open` on Linux and macOS to save the report without opening it. `out/comparison/comparison.csv` contains one measurement row per protocol.

Red tiles mark DATA packet sequences that the channel dropped at least once. The grid follows file byte order, so tile positions illustrate the packet sequence over the image. Hover over a tile to see its sequence and number of lost attempts. Uncheck **Show packet loss** to see the recovered image on its own. Successful ARQ retransmissions recover the dropped data and let both images match the original byte for byte.

#### Report screenshots at 17% packet loss

The [full-size capture](docs/screenshots/report-full.png) includes the summary, both packet-loss overlays, SHA-256 checks, all four performance charts, and the detailed metrics table.

![Full HTML report with summary, packet-loss overlays, performance charts, and detailed metrics](docs/screenshots/report-full.png)

With **Show packet loss** turned off, both recovered images match the original.

![Original and both recovered images with the packet-loss overlays turned off](docs/screenshots/report-recovered-images.png)

### Read the experiment conclusion

The launcher computes the conclusion from the sweep CSVs. `quick` compares the protocols at the chosen loss rate. The full study summarizes the findings for theory, protocol performance, RTO, NAK, burst loss, modulation, and integrity.

#### Full-study output

```
  BEST OVERALL: SR + adaptive RTO (RFC 6298) + adaptive modulation (AMC)
  because
    SR has the highest throughput at 4 of 5 loss levels, including 3 of 4 lossy ones.
      at 20 % loss it is 1.6x faster than GBN and needs 3.4x fewer retransmissions.
    Adaptive RTO needs no more retransmissions than the fixed one in 8 of 8 cases;
    AMC is within 10 % of the best fixed modulation at 7 of 8 usable SNR points;
    when it does NOT matter:
      without loss GBN and SR are equal, and GBN has the simpler receiver;
      NAKs add at most 5 % to SR, so they are optional there (they matter for GBN).
```

Launcher output goes to the git-ignored `out/` directory. The committed full-study data is in `results/`.

> Parallel sweeps give every job its own block of UDP ports. On Windows, Hyper-V/WinNAT reserves port ranges that change after each reboot (`netsh int ipv4 show excludedportrange protocol=udp`), so the sweep first checks each block and skips any that cannot be bound.

## Quick start

```bash
arqsim help                                   # all commands and options
arqsim run --proto gbn --win 8 --loss 0.05 --rtt 50 --reps 5
arqsim run --proto sr  --win 8 --mod 16qam --snr 20 --rto adaptive
arqsim run --proto sr  --mod auto --snr 13 --nak --verbose     # packet-level trace
arqsim amc                                    # which modulation AMC picks per SNR
arqsim ber --snr 0:30:2 --svg ber.svg         # BER theory vs Monte Carlo
arqsim presets                                # list built-in experiment sets
arqsim compare --proto1 sw --proto2 gbn --loss 17 --out out/comparison
arqsim sweep --preset quick --loss 17 --out out/quick
```

Example output (`arqsim run --proto sw --rtt 10 --reps 6 --rto adaptive`):

```
  sw N=1 | loss 0.000 (bernoulli) | RTT 10 ms | RTO adaptive | ideal PHY
  file 50000 bytes in 50 packets, link rate 2000 kbit/s

  rep  integrity    time(ms)  thrpt(kb/s) data_tx   retx    tmo   effic.    util   util_th
  1    PASS            730.8        547.3      50      0      0    1.000   0.278     0.289
  ...
  throughput       mean     550.37  std     2.93  95% CI +-    3.08 kbit/s
```

### Two-process image transfer

`arqsim compare` acts as Server 1 (sender) and starts Server 2 (`server-recv`) as a separate process for each protocol. The channel emulator runs inside Server 2. The default UDP endpoints are `127.0.0.1:50000` and `127.0.0.1:50020`. Both protocols use the same image, endpoints, link settings, and random seed. The default pair is Stop-and-Wait and Go-Back-N.

Use `--proto1` and `--proto2` to select `sw`, `gbn`, or `sr`. Use `--input` for a different image, `--out` for the output directory, `--win` for the window size, `--rtt` for the round-trip delay, and `--ack-loss` to set a separate ACK loss rate. The Windows launcher also accepts `-Proto1`, `-Proto2`, `-Image`, `-Win`, and `-Rtt`.

To transfer the image with one protocol manually, run these in separate terminals from the project root. Start the receiver first.

```bash
arqsim server-recv --proto gbn --loss 17 --out out/received.avif
arqsim server-send --proto gbn
```

Both commands print the file’s SHA-256. `server-send` uses the bundled image by default and accepts `--input` for a different file.

### Three separate processes (the proposal's architecture)

```bash
arqsim channel  --loss 0.1 --rtt 30 --mod qpsk --snr 12             # UDP 50010 / 50011
arqsim receiver --proto sr --win 8 --nak --out received.bin         # UDP 50020
arqsim sender   --proto sr --win 8 --nak --rto adaptive --rtt 30 --input file.bin   # UDP 50000
```

The sender and the receiver both print the SHA-256 of the file, so you can check that the two copies are identical.

## Experiments

| Preset | Question | Runs |
|--------|----------|------|
| `quick`      | SW vs GBN vs SR at one selected loss rate and two RTTs | 18 |
| `proposal`   | The proposal's matrix: SW vs GBN (N = 4, 8, 16), loss 0–20 %, RTT 10–200 ms, 5 runs each | 400 |
| `protocols`  | SW vs GBN vs SR under increasing loss | 75 |
| `modulation` | Throughput of GBN/SR vs SNR for BPSK, QPSK, 16-QAM, 64-QAM and AMC | 270 |
| `rto`        | Fixed 2×RTT vs adaptive RFC 6298 RTO | 80 |
| `burst`      | Independent vs bursty (Gilbert–Elliott) loss | 120 |
| `nak`        | Does NAK-triggered retransmission help? | 80 |

```bash
arqsim sweep --preset all --out results        # every study, ~8 min (8 parallel jobs)
arqsim sweep --proto sw,gbn,sr --loss 0,0.05,0.1 --rtt 20,100 --win 4,16 --reps 3 --out results/custom
arqsim report results/custom/raw.csv           # re-aggregate
arqsim conclude results                        # findings + best protocol/RTO/modulation
arqsim plot results/proposal/summary.csv --x rtt_ms --y throughput_kbps \
            --series protocol,window --where loss=0.05 --out fig.svg
```

Each sweep writes:

* `raw.csv`: one row per run, including seed, integrity, timings, counters and SHA-256
* `summary.csv`: per configuration, the mean, standard deviation and 95 % CI of every metric
* `*.svg`: the figures for the report

The results committed in [`results/`](results/) and discussed in [`docs/RESULTS.md`](docs/RESULTS.md) were produced with exactly these commands.

## Key findings (1 025 runs, details in [`docs/RESULTS.md`](docs/RESULTS.md))

* **Theory is reproduced.** Measured Stop-and-Wait utilisation is within 2 % of `L/R / (RTT + L/R)`.
  GBN saturates once `N·L/R ≥ RTT + L/R`, and the remaining gap is explained by the finite file.
* **Window vs loss.** At RTT 200 ms, GBN (N=16) is 12.5× faster than SW. Under 20 % loss, though, it sends 4.1 copies of every useful packet.
* **Selective Repeat** retransmits only the lost packets (4.5× fewer than GBN). It is up to 64 % faster than GBN under heavy loss and up to 2.3× faster at the edge of an SNR cliff.
* **A fixed RTO of 2×RTT breaks when queueing (`N·L/R`) exceeds the RTT.** The adaptive RFC 6298 RTO removes 88–96 % of the retransmissions there.
* **SR timers must follow the pipe.** Re-arming them on cumulative ACK progress removed all spurious timeouts on slow links (BPSK: 560 → 939 kbit/s).
* **NAKs** speed up GBN by up to 71 % but barely help SR.
* **Burst loss** cuts SW throughput by up to 83 %, yet *more than doubles* GBN throughput at the same average loss rate.
* **Modulation.** Every scheme has a ~3 dB SNR cliff below which ARQ cannot deliver at all. AMC tracks the best scheme from BPSK (939 kbit/s) up to 64-QAM (4 544 kbit/s).
* **Integrity.** Every completed transfer was bit-exact: 0 corrupted files out of 935 completed runs. The 90 aborted runs are all modulation/SNR pairs below the cliff.

## Platform notes

arqsim builds and passes its tests on Windows, Linux and macOS. The *accuracy* of the timing emulation, however, depends on how promptly the OS wakes threads.
Every run reports it: `arqsim run` prints a `channel timing:` line, and the CSVs have `late_mean_ms` / `late_max_ms` (how much later than scheduled the channel released packets).

| Platform | Emulation accuracy |
|----------|--------------------|
| Windows, Linux | Deliveries are on schedule (mean lateness ≈ 0.01 ms). Measured RTTs match the configured ones. |
| macOS | Stop-and-Wait is accurate to ~1-2 ms. With windowed protocols (GBN/SR), deliveries can be **several ms late on average** (6-9 ms on GitHub's macOS runners at RTT 50 ms), because the macOS scheduler preempts the emulator while it waits for the next delivery. Measured RTTs are then higher and throughput lower (by up to ~25 %) than on the other platforms. |

For numbers you intend to report, use Windows or Linux, or check that `late_mean_ms` is close to zero.
The committed [`results/`](results/) were produced on Windows. See [Emulation accuracy](docs/RESULTS.md#emulation-accuracy) for a full-study measurement.

## CI/CD

| Workflow | Trigger | What it does |
|----------|---------|--------------|
| [`ci.yml`](.github/workflows/ci.yml) → **build + unit tests** | every pull request and push to `main` | builds with CMake and runs `ctest` on Ubuntu, macOS and Windows |
| [`ci.yml`](.github/workflows/ci.yml) → **e2e** | every pull request and push to `main`, after the build | runs `./run --preset quick --loss 17` on all three platforms. Checks the 90-second target, both receiver launches, image integrity, the selected DATA/ACK loss in both CSVs, the report overlays, and the quick conclusion. Logs and `out/` are uploaded as artifacts. |
| [`ci.yml`](.github/workflows/ci.yml) → **e2e full study** | every Monday, or by hand (*Run workflow*) | runs `./run --preset all` (1 025 runs) on Ubuntu and checks the `BEST OVERALL` verdict |
| [`release.yml`](.github/workflows/release.yml) | pushing a tag `v*` | builds and tests on all three platforms, then publishes `arqsim-<tag>-linux-x86_64.tar.gz`, `-macos-arm64.tar.gz` and `-windows-x86_64.zip` as a GitHub release |

To publish a release, tag the merged commit with the version in `CMakeLists.txt`.

```bash
tag=vX.Y.Z                      # replace X.Y.Z with project(VERSION)
git tag -a "$tag" -m "arqsim $tag"
git push origin "$tag"
```

[Dependabot](.github/dependabot.yml) checks the GitHub Actions used by these workflows every Monday and opens one grouped PR when they have updates.
The C++ code has no third-party dependencies, so there is nothing else to track.

## Contributing

Open a pull request against `main`. The [PR template](.github/pull_request_template.md) asks what changed, how it was tested (`ctest` and `./run --quick`), and whether `results/` and the docs still match the code.
CI must be green on all three platforms before merging.

## Documentation

* [`docs/REPORT.pdf`](docs/REPORT.pdf): final report (theory, design, methodology, results, discussion)
* [`docs/DESIGN.md`](docs/DESIGN.md): architecture, packet format, channel/PHY model, protocol rules, metric definitions
* [`docs/RESULTS.md`](docs/RESULTS.md): figures and discussion of the experiments

## Project layout

```
src/core        packet format, CRC-32, SHA-256, clocks, trace
src/net         UDP sockets (Winsock2 / BSD)
src/phy         modulation, AWGN, BER theory, AMC
src/channel     loss models + channel emulator
src/arq         SW / GBN / SR sender, receiver, RTO estimators
src/experiment  runner, sweeps/presets, statistics, CSV, SVG charts, HTML image report
src/cli         command-line interface, receiver process launch, and conclusions
src/config.hpp  defaults for the image, loss rate, link settings, and UDP endpoints
assets          bundled AVIF image used in the comparison
tests           unit + end-to-end tests
run, run.ps1    one-command launchers (Linux/macOS, Windows); run.cmd for cmd.exe
.github         CI/CD workflows, Dependabot config, PR template
```

## References

1. J. F. Kurose and K. W. Ross, *Computer Networking: A Top-Down Approach*, 8th ed., Pearson, 2021.
2. A. S. Tanenbaum, N. Feamster, D. J. Wetherall, *Computer Networks*, 6th ed., Pearson, 2021.
3. S. Lin, D. J. Costello Jr., M. J. Miller, "Automatic-repeat-request error-control schemes," *IEEE Commun. Mag.*, 22(12), 1984.
4. J. Postel, "User Datagram Protocol," RFC 768, 1980.
5. D. Bertsekas and R. Gallager, *Data Networks*, 2nd ed., Prentice Hall, 1992.
6. V. Paxson, M. Allman, J. Chu, M. Sargent, "Computing TCP's Retransmission Timer," RFC 6298, 2011.
7. J. G. Proakis and M. Salehi, *Digital Communications*, 5th ed., McGraw-Hill, 2008.
8. E. N. Gilbert, "Capacity of a burst-noise channel," *Bell Syst. Tech. J.*, 39(5), 1960.
9. P. Karn and C. Partridge, "Improving round-trip time estimates in reliable transport protocols," *ACM SIGCOMM*, 1987.
