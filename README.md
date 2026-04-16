# 5G NR RAN with Autonomous Agent Continuity – Phase 2
### Deterministic Identity Continuity Under Dynamic Mobility, Network Partitions, and Scaled Topologies

[![License](https://img.shields.io/badge/License-GPLv2-blue.svg)](LICENSE)
[![ns-3](https://img.shields.io/badge/ns--3-3.30+-green.svg)](https://www.nsnam.org/)
[![C++17](https://img.shields.io/badge/C++-17-blue.svg)](https://isocpp.org/)
[![Phase](https://img.shields.io/badge/Phase-2-purple.svg)]()

---

## Executive Summary

Phase 1 validated the **deterministic identity continuity primitive** in a static 5G RAN simulation environment.

Identity fingerprints remained **invariant across node crash, agent migration, and process restart**, achieving **100% verification success**.

Phase 2 extends validation into realistic, dynamic environments with:

- **Dynamic UE mobility** (`RandomWaypoint`, `RandomWalk`)
- **Seamless handover events**
- **Expanded failure scenarios**
  - Network partition
  - Verifier crash
  - Stack failure
- **Scaled multi-cell topology**
  - `2–7 gNBs`
  - up to `100 UEs`
- **Lease-based authority management**
  - `ACTIVE → SAFE_MODE → ACTIVE`
- **Duplicate agent detection during mobility**
  - `<120 ms latency`

All identity checks succeeded after every failure scenario.

---

## Key Results

| Metric | Result |
|--------|--------|
| Identity verification success rate | **100%** (7 scenarios) |
| Duplicate agent spawns blocked | **100%** (3/3 attempts) |
| Duplicate detection latency | **45–120 ms** |
| SAFE_MODE transition time | **2.0 s** |
| Recovery time after partition | **<1.0 s** |
| Handover interruption | **~50 ms** |
| Throughput degradation after recovery | **<10%** |

> Full simulation outputs are available in `Final-Results-v2/final-report.html`

---

## Repository Structure

```text
ACELOGIC-5G-RAN-Continuity-Test/
│
├── scratch/
│   └── immortal-ran.cc              # Main Phase 2 simulation script
│
├── Final-Results-v2/                # Generated output (git ignored)
│   ├── detailed-metrics.csv
│   ├── verification-log.txt
│   ├── all-metrics.json
│   ├── final-report.html
│   └── nr-immortal.xml
│
├── README.md
└── LICENSE
```

---

## Requirements

- **Linux / macOS / WSL**
- **ns-3 ≥ 3.30**
- **CTTC-LENA 5G NR module**
- **OpenSSL development libraries**
- **C++17 compiler**
  - `g++ ≥ 7`
  - `clang ≥ 6`

Install dependency:

```bash
sudo apt install libssl-dev
```

---

## Installation

### 1) Install ns-3 and NR Module

```bash
git clone https://gitlab.com/nsnam/ns-3-dev.git
cd ns-3-dev

git clone https://gitlab.com/cttc-lena/nr.git contrib/nr

./ns3 configure \
  --enable-examples \
  --enable-tests \
  --enable-modules=nr,point-to-point,internet,applications,mobility,netanim,core

./ns3 build
```

---

### 2) Copy Simulation Script

Place:

```text
immortal-ran.cc
```

inside:

```text
scratch/
```

---

### 3) Build

```bash
./ns3 build
```

---

## Usage

Run from the ns-3 root directory.

### Default Run

```bash
./ns3 run scratch/immortal-ran
```

---

### Custom Topology Run

```bash
./ns3 run "scratch/immortal-ran \
--gNbNum=2 \
--ueNumPergNb=4 \
--mobilityType=RandomWalk \
--time=60"
```

---

## Command-Line Parameters

| Parameter | Default | Description | Range |
|----------|----------|-------------|-------|
| `--time` | `45.0` | Simulation duration (s) | – |
| `--gNbNum` | `1` | Number of gNBs | `2–7` |
| `--ueNumPergNb` | `3` | UEs per gNB | – |
| `--frequency` | `28e9` | Carrier frequency | `0.5e9–100e9` |
| `--bandwidth` | `100e6` | Channel bandwidth | – |
| `--numerology` | `2` | NR numerology | `0–4` |
| `--txpower` | `35` | gNB Tx power (dBm) | – |
| `--mobilityType` | `RandomWaypoint` | Mobility model | `RandomWaypoint`, `RandomWalk` |

---

## Test Scenarios

The simulation automatically executes fault scenarios.

| # | Scenario | Failure Type | Duration | Success |
|---|----------|-------------|----------|---------|
| 1 | Baseline Failure | Duplicate agent | 11 s | N/A |
| 2 | Node Crash + Recovery | Crash/recovery | 2 s | 100% |
| 3 | Agent Migration | Edge migration | 1 s | 100% |
| 4 | Process Restart | Restart | 1 s | 100% |
| 5 | Full Redeploy | Teardown/redeploy | 2 s | 100% |
| 6 | Network Partition | Split network | 10 s | 100% |
| 7 | Verifier Failure | Control plane fault | variable | 100% |

---

## Output Files

All results are written to:

```text
Final-Results-v2/
```

| File | Description |
|------|-------------|
| `detailed-metrics.csv` | Throughput, latency, loss |
| `handover-metrics.csv` | Per-handover metrics |
| `verification-log.txt` | Verification event logs |
| `all-metrics.json` | Full machine-readable dataset |
| `final-report.html` | Interactive report |
| `nr-immortal.xml` | NetAnim trace |
| `visualization-guide.txt` | Colour legend |

---

## NetAnim Visualisation

Launch:

```bash
./netanim-3.108/NetAnim
```

Open:

```text
Final-Results-v2/nr-immortal.xml
```

---

## Colour Legend

| Color | Meaning |
|-------|---------|
| Purple | gNB |
| Lime Green | Primary Edge |
| Red | Crashed Node |
| Bright Green | Recovered |
| Gold | Migrating |
| Magenta | Duplicate Agent |
| Dark Gray | Offline |
| Gray | Origin Offline |

---

## Mobility Models

### RandomWaypoint

- Pause: `2 s`
- Speed: `50–100 m/s`
- Bounds: `[-800,800] × [-400,400]`

### RandomWalk

- Direction update every `2 s`
- Same speed and bounds

---

## Lease Management

- Default lease: **5.0 s**
- States:

```text
ACTIVE → SAFE_MODE → EXPIRED
```

- Auto renewal on successful verification
- Partition > `2 s` triggers `SAFE_MODE`

---

## Performance Highlights

- **Zero identity drift**
- **Deterministic continuity**
- **Split-brain prevention**
- **Fast recovery**
- **Low handover interruption**
- **Scalable multi-cell architecture**

---

## Contributing

Pull requests and issues are welcome.

Please ensure:

- code compiles with ns-3
- all six standard scenarios pass
- results remain reproducible

---

## License

**GNU General Public License v2.0**

See `LICENSE`

---

## Authors

**ACELOGIC Engineering Team**

Repository:  
https://github.com/NOVA1000x/ACELOGIC-5G-RAN-Continuity-Test



---

## Acknowledgements

- ns-3 community
- CTTC-LENA NR developers
- OpenSSL contributors
