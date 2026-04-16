# 5G NR RAN with Autonomous Agent Continuity – Phase 2
### Deterministic Identity Continuity Under Dynamic Mobility, Network Partitions, and Scaled Topologies

[![License](https://img.shields.io/badge/License-GPLv2-blue.svg)](LICENSE)
[![ns-3](https://img.shields.io/badge/ns--3-3.30+-green.svg)](https://www.nsnam.org/)
[![C++17](https://img.shields.io/badge/C++-17-blue.svg)](https://isocpp.org/)
[![Phase](https://img.shields.io/badge/Phase-2-purple.svg)]()

---

## Abstract

This project presents **Phase 2** of a deterministic identity continuity framework for autonomous agents operating within a simulated **5G NR Radio Access Network (RAN)** environment using ns-3.

The framework ensures **persistent and invariant agent identity** across:
- Node failures and recovery
- Process restarts
- Agent migration across edge nodes
- Network partition events
- Multi-cell mobility scenarios

Unlike probabilistic identity systems, this approach enforces **deterministic identity continuity guarantees** under dynamic network conditions.

---

## 1. Executive Summary

Phase 1 validated the deterministic identity continuity primitive in a static simulation environment, demonstrating invariant identity preservation across crash, migration, and restart scenarios.

Phase 2 extends this validation to **realistic and dynamic 5G network conditions**, incorporating mobility, scalability, and fault injection.

Key enhancements include:

- UE mobility models:
  - `RandomWaypoint`
  - `RandomWalk`
- Seamless handover execution under mobility
- Expanded failure injection:
  - Network partitioning
- Scaled topology support:
  - 2–7 gNBs
  - Up to 100 UEs
- Lease-based identity authority management:
  ```
  ACTIVE → SAFE_MODE → ACTIVE
  ```
- Duplicate identity detection during mobility (<120 ms latency)

All scenarios preserved identity invariants with full verification success.

---

## 2. Key Results

| Metric | Result |
|--------|--------|
| Identity verification success rate | **100% (7/7 scenarios)** |
| Duplicate agent prevention | **100% (3/3 cases)** |
| Duplicate detection latency | 45–120 ms |
| SAFE_MODE activation time | 2.0 s |
| Recovery time after partition | <1.0 s |
| Handover interruption time | ~50 ms |
| Throughput degradation post-recovery | <10% |

All metrics confirm stable identity continuity under failure and mobility conditions.

---

## 3. System Architecture

The system is structured around a deterministic identity pipeline:

```
+--------------------------+
| Identity Anchor Layer    |
| (Deterministic Core)     |
+------------+-------------+
             |
+------------v-------------+
| Verification Layer       |
| (Cryptographic State)    |
+------------+-------------+
             |
     +-------+--------+
     |                |
+----v----+    +------v-----+
| Edge A  |    | Edge B     |
| (Agent) |<-->| (Agent)    |
+---------+    +------------+
     ↑              ↑
     └── Mobility & Migration ──┘
```

---

## 4. Repository Structure

```
.
├── scratch/
│   └── immortal-ran.cc        # Main Phase 2 simulation
│
├── Final-Results-v2/          # Generated outputs (ignored in git)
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

## 5. System Requirements

- Operating System: Linux / macOS / WSL
- ns-3 version ≥ 3.30
- CTTC-LENA 5G NR module
- OpenSSL development libraries (`libssl-dev`)
- C++17 compatible compiler (`g++ ≥ 7`, `clang ≥ 6`)

---

## 6. Installation

### 6.1 ns-3 and NR Module Setup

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

### 6.2 Deploy Simulation

```bash
cp immortal-ran.cc scratch/
```

---

### 6.3 Build Project

```bash
./ns3 build
```

---

## 7. Execution

### Default Execution

```bash
./ns3 run scratch/immortal-ran
```

---

### Parameterized Execution

```bash
./ns3 run "scratch/immortal-ran \
--gNbNum=2 \
--ueNumPergNb=4 \
--mobilityType=RandomWalk \
--time=60"
```

---

## 8. Simulation Parameters

| Parameter | Default | Description |
|----------|--------|-------------|
| `--time` | 45.0 | Simulation duration (seconds) |
| `--gNbNum` | 1 | Number of gNB nodes |
| `--ueNumPergNb` | 3 | UEs per gNB |
| `--frequency` | 28 GHz | Carrier frequency |
| `--bandwidth` | 100 MHz | Channel bandwidth |
| `--numerology` | 2 | NR numerology index |
| `--txpower` | 35 dBm | Transmission power |
| `--mobilityType` | RandomWaypoint | Mobility model |

---

## 9. Test Scenarios

The framework executes the following fault injection scenarios:

| # | Scenario | Type | Duration | Outcome |
|--|----------|------|----------|---------|
| 1 | Baseline | Duplicate agent detection | 11 s | N/A |
| 2 | Node Crash | Failure & recovery | 2 s | 100% |
| 3 | Migration | Edge transfer | 1 s | 100% |
| 4 | Restart | Process restart | 1 s | 100% |
| 5 | Redeployment | Full system reset | 2 s | 100% |
| 6 | Partition | Network split | 10 s | 100% |
| 7 | Verifier Fault | Control-plane failure | variable | 100% |

---

## 10. Output Artifacts

All outputs are stored in:

```
Final-Results-v2/
```

| File | Description |
|------|-------------|
| `detailed-metrics.csv` | Network performance metrics |
| `verification-log.txt` | Identity verification traces |
| `all-metrics.json` | Full structured dataset |
| `final-report.html` | Interactive analysis report |
| `nr-immortal.xml` | NetAnim visualization trace |

---

## 11. Visualization

Launch NetAnim:

```bash
./netanim-3.108/NetAnim
```

Open:

```
Final-Results-v2/nr-immortal.xml
```

---

## 12. Mobility Models

### RandomWaypoint
- Pause time: 2s
- Speed: 50–100 m/s
- Simulation area: [-800,800] × [-400,400]

### RandomWalk
- Direction update interval: 2s
- Same speed and spatial bounds

---

## 13. Lease-Based Identity Management

Identity authority is governed using a lease mechanism:

```
ACTIVE → SAFE_MODE → EXPIRED
```

- Automatic renewal upon successful verification
- Transition to SAFE_MODE triggered after >2s disruption
- Ensures continuity under transient failures

---

## 14. Performance Summary

The system demonstrates:

- Deterministic identity invariance
- Robust split-brain prevention
- Low-latency recovery mechanisms
- Stable multi-cell scalability
- Minimal performance degradation under failure

---

## 15. Contributing

Contributions are welcome.

All submissions must ensure:
- Successful compilation under ns-3
- Reproducibility of all scenarios
- Preservation of deterministic identity guarantees

---

## 16. License

This project is licensed under the **GNU General Public License v2.0**.

---

## 17. Authors

**ACELOGIC Engineering Team**

Repository:  
https://github.com/Tes-hope/Deterministic-AI-Identity-Continuity-Phase-2

---

## 18. Acknowledgements

- ns-3 development community
- CTTC-LENA NR module maintainers
- OpenSSL project
