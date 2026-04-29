# 5G NR RAN with Deterministic Identity Continuity — Phase 2
### Experimental Validation Under Mobility, Failure, and Network Partition

[![License](https://img.shields.io/badge/License-GPLv2-blue.svg)](LICENSE)
[![ns-3](https://img.shields.io/badge/ns--3-3.30+-green.svg)](https://www.nsnam.org/)
[![C++17](https://img.shields.io/badge/C++-17-blue.svg)](https://isocpp.org/)
[![Phase](https://img.shields.io/badge/Phase-2-purple.svg)]()

---

## Abstract

This project presents **Phase 2** of a deterministic identity continuity framework for autonomous agents operating within a simulated **5G NR Radio Access Network (RAN)** using ns-3.

The framework ensures **persistent and invariant agent identity** across:

- Node failures and recovery  
- Process restarts  
- Agent migration across edge nodes  
- Network partition events  

Unlike probabilistic identity systems, this approach enforces **deterministic identity continuity guarantees** under dynamic and degraded network conditions.

---

## 1. Executive Summary

Phase 1 validated deterministic identity continuity in a controlled environment.

Phase 2 extends validation into **dynamic 5G network conditions**, including:

- mobility models (RandomWaypoint, RandomWalk)  
- fault injection (crash, restart, partition)  
- distributed execution across edge nodes  

### Core Result

All tested lifecycle scenarios:

```
Crash → Recovery
Migration
Restart
```

resulted in:

```
✓ identity re-verification success
✓ zero identity divergence
```

---

## 2. Key Results (Validated)

| Metric | Result |
|--------|--------|
| Verification Success Rate | **100% (3/3 events)** |
| Verification Failures | **0** |
| Verification Latency | ~2–9 ms |
| Packet Loss During Stress | up to **45%** |
| Identity Continuity | **Maintained in all tested scenarios** |

---

## Critical Finding

> **Identity continuity remained invariant even under severe network degradation.**

---

## Important Clarification

This project does **NOT** claim:

- network performance improvement  
- latency optimization  
- throughput gains  

Instead, it validates:

```
Correct execution behavior under failure conditions
```

---

## 3. System Architecture

```
+--------------------------+
| Identity Anchor Layer    |
| (Deterministic Core)     |
+------------+-------------+
             |
+------------v-------------+
| Verification Layer       |
| (Continuity Validation)  |
+------------+-------------+
             |
     +-------+--------+
     |                |
+----v----+    +------v-----+
| Edge A  |<-->| Edge B     |
| (Agent) |    | (Agent)    |
+---------+    +------------+
     ↑              ↑
     └── Migration & Mobility ──┘
```

---

## 4. Identity Model

### Canonical Identity

```
fingerprint = SHA-256(canonical(agent_metadata))
```

### Purpose Binding

```
purposeHash = SHA3-256(mission)
```

### Authority Model

```
ACTIVE → SAFE_MODE → EXPIRED
```

Execution requires:

- valid fingerprint  
- valid purpose binding  
- active lease  

---

## 5. Scenario Behavior Summary

| Scenario          | Failure Type         | Downtime | Packet Loss | Verification | Result |
|------------------|--------------------|----------|-------------|-------------|--------|
| Baseline Failure | Split-Brain         | 11s      | 6.58%       | 0           | No control |
| Node Crash       | Crash + Recovery    | 2s       | 0%          | 1           | ✓ Restored |
| Migration        | Agent Migration     | 0s       | 40.59%      | 1           | ✓ Preserved |
| Restart          | Process Restart     | 0s       | 38.31%      | 1           | ✓ Restored |

---

## 6. Simulation Replay (NetAnim)

This repository includes a **full event replay**:

```
Final-Results-v2/nr-immortal.xml
```

---

### Run Visualization

```bash
./netanim-3.108/NetAnim
```

Open:

```
Final-Results-v2/nr-immortal.xml
```

---

### What to Observe

| Time | Event |
|------|------|
| 1–11s | Duplicate agents (split-brain) |
| 20s | Node crash |
| 22s | Identity restored |
| 25s | Migration |
| 30s | Restart |
| 40–45s | Network partition |

---

### Visual Legend

| Color | Meaning |
|------|--------|
| MAGENTA | Duplicate agents (no identity enforcement) |
| GREEN | Canonical identity (validated) |
| RED | Failure |
| GOLD | Migration |

---

### Key Insight

> **This replay shows exactly when identity is valid vs when it is broken.**

---

## 7. Repository Structure

```
.
├── scratch/
│   └── immortal-ran.cc
│
├── Final-Results-v2/
│   ├── final-report.html
│   ├── scenario-summary.csv
│   ├── verification-log.txt
│   ├── nr-immortal.xml
│   ├── detailed-metrics.csv
│   └── all-metrics.json
│
├── README.md
└── LICENSE
```

---

## 8. Data Artifacts

### Identity Layer
- `verification-log.txt`
- identity continuity events

### Network Layer
- throughput, latency, packet loss

### RAN Layer
- MAC / PDCP / RLC traces

### Visualization
- `nr-immortal.xml` (NetAnim replay)

---

## 9. Installation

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

## 10. Execution

```bash
./ns3 run scratch/immortal-ran
```

---

## 11. Reproducibility

All results are reproducible using:

- provided simulation parameters  
- ns-3 configuration  
- included output artifacts  

---

## 12. Limitations

- simulation-based (ns-3, not real hardware RAN)
- limited verification events (lifecycle-triggered)
- no handovers triggered in this run
- latency reflects simulation delay, not real-world 5G latency

---

## 13. What This Validates

```
✔ deterministic identity invariance
✔ correct recovery after failure
✔ continuity across migration
✔ independence from network instability
```

---

## 14. What This Does NOT Validate

```
✖ large-scale statistical behavior
✖ production RAN deployment
✖ adversarial conditions
✖ continuous real-time verification
```

---

## 15. Positioning

This is **not**:

- a performance optimization system  
- a scheduler  
- an orchestration framework  

---

This **is**:

```
A deterministic identity continuity primitive
for distributed autonomous systems
```

---

## 16. Authors

**ACELOGIC Engineering Team**

---

## 17. License

GNU GPL v2.0

---

# Final Statement

> **This work demonstrates that identity can be enforced as a deterministic property of execution — not just metadata.**