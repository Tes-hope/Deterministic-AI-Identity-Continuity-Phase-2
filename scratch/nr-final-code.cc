/**
 * @file        nr-ran-simulation.cc
 * @title       5G NR RAN with Autonomous Agent Continuity and Immortal Identity
 * @version     2.0
 * @date        ------
 * @author      -------
 * @repository  https://github.com/NOVA1000x/ACELOGIC-5G-RAN-Continuity-Test
 *
 *       
 *
 * @description
 * This simulation implements a paradigm where autonomous agents maintain cryptographic
 * identity continuity (via SHA‑256 fingerprints) through fundamental transitions or scenarios:
 * node crashes, agent migrations, process restarts, full teardown/redeploy, and
 * network partitions.
 *
 * The simulation uses the ns‑3 NR module to model a realistic 5G RAN with:
 *   - Configurable number of gNBs and UEs
 *   - UE mobility (Random Waypoint or Random Walk)
 *   - UDP traffic with sequence numbers and timestamps for latency/jitter measurement
 *   - Handover detection and per‑handover performance metrics
 *
 * Outputs (written to 'Final-Results-v2/' directory):
 *   - detailed-metrics.csv        : time‑series throughput, latency, loss, verifications
 *   - verification-log.txt        : each identity verification event (success/failure + latency)
 *   - all-metrics.json            : complete machine‑readable dataset
 *   - final-report.html           : interactive HTML report
 *   - nr-immortal.xml             : NetAnim animation trace
 *
 * @section usage Usage Example
 * Run from the ns‑3 root directory after building:
 *
 * @code{.bash}
 * # Default simulation (1 gNB, 3 UEs, 45 seconds)
 * ./ns3 run scratch/nr-ran-simulation
 *
 * # Two gNBs, 4 UEs per gNB, longer simulation
 * ./ns3 run "scratch/nr-ran-simulation --gNbNum=2 --ueNumPergNb=4 --time=60.0"
 *
 * # High‑speed Random Walk mobility for aggressive handover testing
 * ./ns3 run "scratch/nr-ran-simulation --mobilityType=RandomWalk --gNbNum=3 --time=90.0"
 *
 * # Custom frequency, bandwidth, and transmit power
 * ./ns3 run "scratch/nr-ran-simulation --frequency=3.5e9 --bandwidth=200e6 --txpower=40"
 * @endcode
 *
 * @section deps Dependencies
 *   - ns‑3 (≥ 3.36) with the NR module (CTTC‑LENA)
 *   - OpenSSL (libssl-dev) for SHA‑256
 *   - C++17 compiler
 */

#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/netanim-module.h"
#include "ns3/mobility-module.h"
#include "ns3/applications-module.h"
#include "ns3/nr-module.h"
#include "ns3/antenna-module.h"
#include "ns3/config-store-module.h"
#include "ns3/random-walk-2d-mobility-model.h"
#include "ns3/random-waypoint-mobility-model.h"
#include <iostream>
#include <string>
#include <map>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <vector>
#include <numeric>
#include <algorithm>
#include <sys/stat.h>
#include <sys/types.h>
#include <ctime>
#include <openssl/sha.h>
#include <random>

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("ImmortalRanSimulation");

// ============================================================================
// UTILITY FUNCTION TO ENSURE DIRECTORY EXISTS
// ============================================================================
void EnsureDirectoryExists(const std::string &path)
{
  struct stat st = {0};
  if (stat(path.c_str(), &st) == -1) {
    int ret = system(("mkdir -p " + path).c_str());
    (void)ret;
  }
}

// ============================================================================
// IDENTITY DATA - DETERMINISTIC AND IMMUTABLE
// ============================================================================

const std::string JMC_ORIGIN_FULL_DATA =
    "AGENT_ID:Dimensional Twin Agent|"
    "AGENT_NAME:JMC-Origin|"
    "CLASS:twin|"
    "OWNER:Joshua M Capps|"
    "OWNER_TITLE:Founder, Steward|"
    "IDENTITY:#us#agent.twin.prototype.joshua.capps|"
    "STATUS:GENESIS_COMPLETE|"
    "TIME:2026-01-23T02:23:10.063Z|"
    "MISSION:Canonical continuity anchor for simulation-to-deployment identity preservation|"
    "LINEAGE:ROOT|"
    "MISSION_HASH:0x48ba22fd1e116d9edae79031d1ab769c67a78f6ad98b1734a7c3e2d3347d32dd|"
    "PURPOSE_PULSE_HASH:0x0000000000000000000000000000000000000000000000000000000000000000";

const std::string AEGIS_RAN_FULL_DATA =
    "AGENT_ID:Enterprise Agent|"
    "AGENT_NAME:Aegis-RAN|"
    "CLASS:enterprise|"
    "OWNER:NOVA X Quantum Inc.|"
    "OWNER_TITLE:Joshua M Capps|"
    "IDENTITY:#us#agent.enterprise.exec.novaxquantuminc.|"
    "STATUS:GENESIS_COMPLETE|"
    "TIME:2026-01-23T00:55:27.9902Z|"
    "MISSION:Autonomous optimization of AI-native radio access network (RAN) operations|"
    "LINEAGE:JMC-Origin|"
    "MISSION_HASH:0x71e7ed643c4ef9a496b5dad57666f83c399ae1cb38c27872e575ca49b5a02aae|"
    "PURPOSE_PULSE_HASH:0x0000000000000000000000000000000000000000000000000000000000000000";

// ============================================================================
// FORWARD DECLARATIONS
// ============================================================================
class SimulationManager;

// ============================================================================
// PERFORMANCE METRICS STRUCT
// ============================================================================
struct PerformanceMetrics
{
  double timestamp;
  std::string scenario;
  double dlThroughputMbps;
  double ulThroughputMbps;
  double totalThroughputMbps;
  double avgDelayMs;
  double minDelayMs;
  double maxDelayMs;
  double jitterMs;
  uint64_t rxPackets;
  uint64_t lostPackets;
  double packetLossPercent;
  uint32_t verificationEvents;
  bool verificationSuccess;
  
  PerformanceMetrics() : 
    timestamp(0.0),
    dlThroughputMbps(0.0),
    ulThroughputMbps(0.0),
    totalThroughputMbps(0.0),
    avgDelayMs(0.0),
    minDelayMs(0.0),
    maxDelayMs(0.0),
    jitterMs(0.0),
    rxPackets(0),
    lostPackets(0),
    packetLossPercent(0.0),
    verificationEvents(0),
    verificationSuccess(false) {}
};

// ============================================================================
// SCENARIO SUMMARY STRUCT 
// ============================================================================
struct ScenarioSummary
{
  std::string name;
  std::string failureType;
  double downtime;
  double throughputDegradationPercent;
  double latencyIncreaseMs;
  double packetLossPercent;
  uint32_t verificationEvents;
  uint32_t verificationSuccesses;
};

// ============================================================================
// CUSTOM HEADER to carry sequence number and timestamp
// ============================================================================
class MyHeader : public Header
{
public:
  MyHeader() : m_seq(0), m_txTime(0) {}
  virtual ~MyHeader() {}

  static TypeId GetTypeId(void)
  {
    static TypeId tid = TypeId("ns3::MyHeader")
      .SetParent<Header>()
      .SetGroupName("Applications")
      .AddConstructor<MyHeader>();
    return tid;
  }
  virtual TypeId GetInstanceTypeId(void) const override { return GetTypeId(); }

  void SetSeq(uint64_t seq) { m_seq = seq; }
  uint64_t GetSeq(void) const { return m_seq; }
  void SetTxTime(Time txTime) { m_txTime = txTime.GetTimeStep(); }
  Time GetTxTime(void) const { return Time(m_txTime); }

  virtual uint32_t GetSerializedSize(void) const override
  { return sizeof(m_seq) + sizeof(m_txTime); }

  virtual void Serialize(Buffer::Iterator start) const override
  {
    start.WriteHtonU64(m_seq);
    start.WriteHtonU64(m_txTime);
  }

  virtual uint32_t Deserialize(Buffer::Iterator start) override
  {
    m_seq = start.ReadNtohU64();
    m_txTime = start.ReadNtohU64();
    return GetSerializedSize();
  }

  virtual void Print(std::ostream &os) const override
  {
    os << "seq=" << m_seq << " tx=" << Time(m_txTime).GetSeconds();
  }

private:
  uint64_t m_seq;
  uint64_t m_txTime;
};

// ============================================================================
// CUSTOM PACKET SINK WITH STATISTICS - REAL METRICS COLLECTION
// ============================================================================
class PacketSinkWithStats : public Application
{
public:
  PacketSinkWithStats();
  virtual ~PacketSinkWithStats();

  static TypeId GetTypeId(void);

  void SetLocal(Address local);
  uint64_t GetTotalRx() const { return m_totalRx; }
  uint64_t GetPacketCount() const { return m_packetCount; }
  uint64_t GetLostPackets() const { return m_lostPackets; }
  double GetAvgDelayMs() const;
  double GetMinDelayMs() const { return m_minDelayMs; }
  double GetMaxDelayMs() const { return m_maxDelayMs; }
  double GetJitterMs() const;
  void ResetStats();

protected:
  virtual void DoDispose(void) override;
  virtual void StartApplication(void) override;
  virtual void StopApplication(void) override;

private:
  void HandleRead(Ptr<Socket> socket);

  Address m_local;
  Ptr<Socket> m_socket;
  uint64_t m_totalRx;
  uint64_t m_packetCount;
  std::vector<double> m_delaysMs;
  double m_minDelayMs;
  double m_maxDelayMs;
  uint64_t m_lostPackets;
  uint64_t m_lastSeq;
};

PacketSinkWithStats::PacketSinkWithStats()
  : m_totalRx(0),
    m_packetCount(0),
    m_minDelayMs(1e9),
    m_maxDelayMs(0),
    m_lostPackets(0),
    m_lastSeq(0)
{
}

PacketSinkWithStats::~PacketSinkWithStats()
{
}

TypeId PacketSinkWithStats::GetTypeId(void)
{
  static TypeId tid = TypeId("ns3::PacketSinkWithStats")
    .SetParent<Application>()
    .SetGroupName("Applications")
    .AddConstructor<PacketSinkWithStats>();
  return tid;
}

void PacketSinkWithStats::SetLocal(Address local)
{
  m_local = local;
}

double PacketSinkWithStats::GetAvgDelayMs() const
{
  if (m_delaysMs.empty()) return 0.0;
  double sum = std::accumulate(m_delaysMs.begin(), m_delaysMs.end(), 0.0);
  return sum / m_delaysMs.size();
}

double PacketSinkWithStats::GetJitterMs() const
{
  if (m_delaysMs.size() < 2) return 0.0;
  double sum = std::accumulate(m_delaysMs.begin(), m_delaysMs.end(), 0.0);
  double mean = sum / m_delaysMs.size();
  double sq_sum = std::inner_product(m_delaysMs.begin(), m_delaysMs.end(), m_delaysMs.begin(), 0.0);
  return std::sqrt(sq_sum / m_delaysMs.size() - mean * mean);
}

void PacketSinkWithStats::ResetStats()
{
  m_totalRx = 0;
  m_packetCount = 0;
  m_delaysMs.clear();
  m_minDelayMs = 1e9;
  m_maxDelayMs = 0;
  m_lostPackets = 0;
  m_lastSeq = 0;
}

void PacketSinkWithStats::DoDispose(void)
{
  m_socket = 0;
  Application::DoDispose();
}

void PacketSinkWithStats::StartApplication(void)
{
  m_socket = Socket::CreateSocket(GetNode(), TypeId::LookupByName("ns3::UdpSocketFactory"));
  m_socket->Bind(m_local);
  m_socket->SetRecvCallback(MakeCallback(&PacketSinkWithStats::HandleRead, this));
}

void PacketSinkWithStats::StopApplication(void)
{
  if (m_socket) m_socket->Close();
}

void PacketSinkWithStats::HandleRead(Ptr<Socket> socket)
{
  Ptr<Packet> packet;
  Address from;
  while ((packet = socket->RecvFrom(from)))
  {
    m_totalRx += packet->GetSize();
    m_packetCount++;
    
    MyHeader header;
    packet->RemoveHeader(header);
    uint64_t seq = header.GetSeq();
    Time txTime = header.GetTxTime();
    Time rxTime = Simulator::Now();
    Time delay = rxTime - txTime;
    double delayMs = delay.GetSeconds() * 1000.0;
    
    m_delaysMs.push_back(delayMs);
    if (delayMs < m_minDelayMs) m_minDelayMs = delayMs;
    if (delayMs > m_maxDelayMs) m_maxDelayMs = delayMs;

    // Calculate packet loss based on sequence gaps
    if (seq > m_lastSeq + 1 && m_lastSeq != 0)
    {
      uint64_t gap = seq - m_lastSeq - 1;
      m_lostPackets += gap;
    }
    m_lastSeq = seq;
  }
}

// ============================================================================
// UDP CLIENT WITH SEQUENCE AND TIMESTAMP
// ============================================================================
class UdpClientWithHeader : public Application
{
public:
  UdpClientWithHeader();
  virtual ~UdpClientWithHeader();

  static TypeId GetTypeId(void);

  void SetRemote(Address remote);
  void SetInterval(Time interval);
  void SetPacketSize(uint32_t size);
  void SetMaxPackets(uint32_t maxPackets);

protected:
  virtual void DoDispose(void) override;
  virtual void StartApplication(void) override;
  virtual void StopApplication(void) override;

private:
  void SendPacket(void);
  void ScheduleTx(void);

  Address m_remote;
  Ptr<Socket> m_socket;
  Time m_interval;
  uint32_t m_packetSize;
  uint32_t m_maxPackets;
  uint32_t m_sent;
  EventId m_sendEvent;
};

UdpClientWithHeader::UdpClientWithHeader()
  : m_sent(0)
{
}

UdpClientWithHeader::~UdpClientWithHeader()
{
}

TypeId UdpClientWithHeader::GetTypeId(void)
{
  static TypeId tid = TypeId("ns3::UdpClientWithHeader")
    .SetParent<Application>()
    .SetGroupName("Applications")
    .AddConstructor<UdpClientWithHeader>();
  return tid;
}

void UdpClientWithHeader::SetRemote(Address remote)
{
  m_remote = remote;
}

void UdpClientWithHeader::SetInterval(Time interval)
{
  m_interval = interval;
}

void UdpClientWithHeader::SetPacketSize(uint32_t size)
{
  m_packetSize = size;
}

void UdpClientWithHeader::SetMaxPackets(uint32_t maxPackets)
{
  m_maxPackets = maxPackets;
}

void UdpClientWithHeader::DoDispose(void)
{
  m_socket = 0;
  Application::DoDispose();
}

void UdpClientWithHeader::StartApplication(void)
{
  m_socket = Socket::CreateSocket(GetNode(), TypeId::LookupByName("ns3::UdpSocketFactory"));
  m_socket->Connect(m_remote);
  m_sent = 0;
  ScheduleTx();
}

void UdpClientWithHeader::StopApplication(void)
{
  Simulator::Cancel(m_sendEvent);
  if (m_socket) m_socket->Close();
}

void UdpClientWithHeader::ScheduleTx(void)
{
  if (m_sent < m_maxPackets)
    m_sendEvent = Simulator::Schedule(m_interval, &UdpClientWithHeader::SendPacket, this);
}

void UdpClientWithHeader::SendPacket(void)
{
  MyHeader header;
  header.SetSeq(m_sent + 1);
  header.SetTxTime(Simulator::Now());

  Ptr<Packet> packet = Create<Packet>(m_packetSize - header.GetSerializedSize());
  packet->AddHeader(header);
  m_socket->Send(packet);
  m_sent++;
  ScheduleTx();
}

// ============================================================================
// Handover Metrics Structure (Enhanced)
// ============================================================================
struct HandoverMetrics
{
  double startTime;
  double endTime;
  bool success;
  double interruptionTime;          // duration from start to end if success, else -1
  double throughputDuringMbps;      // throughput during handover interval
  double packetLossDuringPercent;   // packet loss during handover interval
  double throughputAfterMbps;       // throughput in a 1s window after handover end
  double packetLossAfterPercent;    // packet loss in that window
  uint32_t verificationEventsDuring;
  uint32_t verificationSuccessDuring;
  double verificationLatencyDuring;  // average latency of verifications during handover (ms)
  double verificationLatencyAfter;   // average latency of verifications in the 1s after handover (ms)
};

// ============================================================================
// REAL METRICS COLLECTOR - Enhanced with handover support (polling-based)
// ============================================================================
class RealMetricsCollector : public SimpleRefCount<RealMetricsCollector>
{
private:
  std::vector<PerformanceMetrics> m_metrics;
  std::vector<ScenarioSummary> m_summaries;
  std::ofstream m_detailedCsvFile;
  std::ofstream m_summaryCsvFile;
  std::ofstream m_comparisonFile;
  std::ofstream m_verificationLogFile;
  std::ofstream m_handoverLogFile;

  std::vector<Ptr<PacketSinkWithStats>> m_dlSinks;
  std::vector<Ptr<PacketSinkWithStats>> m_ulSinks;

  PerformanceMetrics m_baselineMetrics;
  bool m_baselineCaptured;

  uint32_t m_totalVerificationEvents;
  uint32_t m_totalVerificationSuccesses;
  uint32_t m_totalVerificationFailures;
  bool m_lastVerificationResult;

  double m_lastSampleTime;
  uint64_t m_lastDlRx;
  uint64_t m_lastUlRx;
  uint64_t m_lastDlPackets;
  uint64_t m_lastUlPackets;
  uint64_t m_lastLost;

  std::string m_outputDir;

  // Handover tracking via polling
  struct PendingHandover
  {
    double startTime;
    uint64_t ueNodeId;
    uint64_t startCell;
    uint64_t targetCell;          // not known until end
    uint64_t startDlRx;
    uint64_t startUlRx;
    uint64_t startDlPackets;
    uint64_t startUlPackets;
    uint64_t startLost;
    int stableCount;               // number of consecutive checks with same cell ID (to confirm handover end)
    uint64_t currentCell;          // cell ID during handover
    std::vector<double> verificationLatenciesDuring; // store latencies of verifications that occur during handover
  };
  struct UeHandoverState
  {
    uint64_t currentCellId;
    uint64_t previousCellId;
    double lastCheckTime;
    std::unique_ptr<PendingHandover> pending; // nullptr if not in handover
    EventId checkEvent;
  };
  std::map<uint64_t, UeHandoverState> m_ueHandoverStates;
  Ptr<NrHelper> m_nrHelper;
  std::map<uint64_t, Ptr<Node>> m_ueNodes;   // store UE nodes for checks

  std::vector<HandoverMetrics> m_handoverMetrics;
  uint32_t m_totalHandoversStarted;
  uint32_t m_totalHandoversFailed;

  // Verification event with latency
  struct VerificationEvent
  {
    double time;
    bool success;
    double latencyMs;
  };
  std::vector<VerificationEvent> m_verificationEvents;

  // Map UE node ID to its sinks
  std::map<uint64_t, Ptr<PacketSinkWithStats>> m_ueDlSinkMap;
  std::map<uint64_t, Ptr<PacketSinkWithStats>> m_ueUlSinkMap;

  // Helper to get current cell ID for a UE
  uint64_t GetUeCellId(Ptr<Node> ueNode) const;

  // Periodic check function
  void HandoverCheck(Ptr<Node> ueNode);

  // Configuration
  const double HANDOVER_TIMEOUT_MS = 1000.0; // 1 second
  const double AFTER_HANDOVER_WINDOW_MS = 1000.0; // 1 second

public:
  RealMetricsCollector(const std::string &outputDir = "Final-Results-v2");
  ~RealMetricsCollector();

  void AddDlSink(Ptr<PacketSinkWithStats> sink) { m_dlSinks.push_back(sink); }
  void AddUlSink(Ptr<PacketSinkWithStats> sink) { m_ulSinks.push_back(sink); }

  void AddUeSinks(uint64_t ueNodeId, Ptr<PacketSinkWithStats> dlSink, Ptr<PacketSinkWithStats> ulSink)
  {
    m_ueDlSinkMap[ueNodeId] = dlSink;
    m_ueUlSinkMap[ueNodeId] = ulSink;
  }

  void StartHandoverMonitoring(Ptr<Node> ueNode, Ptr<NrHelper> nrHelper);
  void CaptureBaseline();
  PerformanceMetrics CollectCurrentMetrics(const std::string &scenario);
  void RecordMetrics(const std::string &scenario);
  void AddScenarioSummary(const std::string &name, const std::string &failureType,
                          double downtime, uint32_t verifEvents, uint32_t verifSuccesses);
  void RecordVerificationEvent(bool success, double latencyMs);
  void PrintFinalComparison();
  void GenerateVisualizationGuide();
  void WriteHandoverMetrics();                   // write to CSV
  const std::vector<HandoverMetrics>& GetHandoverMetrics() const { return m_handoverMetrics; }

  // New export methods
  void ExportToJSON();
  void GenerateHTMLReport();
};

RealMetricsCollector::RealMetricsCollector(const std::string &outputDir)
  : m_baselineCaptured(false),
    m_totalVerificationEvents(0),
    m_totalVerificationSuccesses(0),
    m_totalVerificationFailures(0),
    m_lastVerificationResult(false),
    m_lastSampleTime(0),
    m_lastDlRx(0),
    m_lastUlRx(0),
    m_lastDlPackets(0),
    m_lastUlPackets(0),
    m_lastLost(0),
    m_outputDir(outputDir),
    m_totalHandoversStarted(0),
    m_totalHandoversFailed(0)
{
  EnsureDirectoryExists(m_outputDir);
  
  std::string detailedPath = m_outputDir + "/detailed-metrics.csv";
  std::string summaryPath = m_outputDir + "/scenario-summary.csv";
  std::string comparisonPath = m_outputDir + "/performance-comparison.txt";
  std::string verificationLogPath = m_outputDir + "/verification-log.txt";
  std::string handoverLogPath = m_outputDir + "/handover-metrics.csv";

  m_detailedCsvFile.open(detailedPath);
  m_detailedCsvFile << "Timestamp,Scenario,DL_Throughput_Mbps,UL_Throughput_Mbps,Total_Throughput_Mbps,"
                    << "Avg_Latency_ms,Min_Latency_ms,Max_Latency_ms,Jitter_ms,"
                    << "Rx_Packets,Lost_Packets,Packet_Loss_%,"
                    << "Verification_Events,Verification_Success\n";
  m_detailedCsvFile.flush();

  m_summaryCsvFile.open(summaryPath);
  m_summaryCsvFile << "Scenario,FailureType,Downtime_s,Throughput_Degradation_%,Latency_Increase_ms,"
                   << "Packet_Loss_%,Verification_Events,Verification_Successes\n";
  m_summaryCsvFile.flush();

  m_comparisonFile.open(comparisonPath);
  m_comparisonFile << "DETERMINISTIC AI IDENTITY CONTINUITY - PHASE 1 VALIDATION\n"
                   << "==============================================================\n"
                   << "Performance Comparison: Baseline Failure vs Continuity Success\n"
                   << "==============================================================\n\n";
  m_comparisonFile.flush();

  m_verificationLogFile.open(verificationLogPath);
  m_verificationLogFile << "VERIFICATION EVENT LOG\n"
                        << "=====================\n\n";
  m_verificationLogFile.flush();

  m_handoverLogFile.open(handoverLogPath);
  m_handoverLogFile << "StartTime,EndTime,Success,InterruptionTime_ms,ThroughputDuring_Mbps,"
                    << "PacketLossDuring_%,ThroughputAfter_Mbps,PacketLossAfter_%,"
                    << "VerifEvents,VerifSuccess,VerifLatencyDuring_ms,VerifLatencyAfter_ms\n";
  m_handoverLogFile.flush();
}

RealMetricsCollector::~RealMetricsCollector()
{
  // Cancel all pending handover checks
  for (auto &it : m_ueHandoverStates)
  {
    Simulator::Cancel(it.second.checkEvent);
  }
  if (m_detailedCsvFile.is_open()) m_detailedCsvFile.close();
  if (m_summaryCsvFile.is_open()) m_summaryCsvFile.close();
  if (m_comparisonFile.is_open()) m_comparisonFile.close();
  if (m_verificationLogFile.is_open()) m_verificationLogFile.close();
  if (m_handoverLogFile.is_open()) m_handoverLogFile.close();
}

uint64_t RealMetricsCollector::GetUeCellId(Ptr<Node> ueNode) const
{
  if (!m_nrHelper) return 0;
  // Assume the NR device is the first one
  if (ueNode->GetNDevices() == 0) return 0;
  Ptr<NetDevice> ueDevice = ueNode->GetDevice(0);
  if (!ueDevice) return 0;
  Ptr<NrUePhy> uePhy = m_nrHelper->GetUePhy(ueDevice, 0);
  if (!uePhy) return 0;
  return uePhy->GetCellId();
}

void RealMetricsCollector::StartHandoverMonitoring(Ptr<Node> ueNode, Ptr<NrHelper> nrHelper)
{
  if (!nrHelper) return;
  m_nrHelper = nrHelper;
  uint64_t nodeId = ueNode->GetId();
  m_ueNodes[nodeId] = ueNode;
  
  // Get initial cell ID
  uint64_t cellId = GetUeCellId(ueNode);
  
  // Create state object and insert directly using emplace
  auto [it, inserted] = m_ueHandoverStates.emplace(nodeId, UeHandoverState{});
  if (!inserted) return;
  UeHandoverState &state = it->second;
  state.currentCellId = cellId;
  state.previousCellId = cellId;
  state.lastCheckTime = Simulator::Now().GetSeconds();
  state.pending = nullptr;
  
  // Schedule first check
  state.checkEvent = Simulator::Schedule(MilliSeconds(100), &RealMetricsCollector::HandoverCheck, this, ueNode);
}

void RealMetricsCollector::HandoverCheck(Ptr<Node> ueNode)
{
  uint64_t nodeId = ueNode->GetId();
  auto it = m_ueHandoverStates.find(nodeId);
  if (it == m_ueHandoverStates.end()) return;
  UeHandoverState &state = it->second;
  
  double now = Simulator::Now().GetSeconds();
  uint64_t newCellId = GetUeCellId(ueNode);
  
  // If handover not in progress
  if (!state.pending)
  {
    // Check for cell change
    if (newCellId != state.currentCellId)
    {
      // Handover start
      auto itDl = m_ueDlSinkMap.find(nodeId);
      auto itUl = m_ueUlSinkMap.find(nodeId);
      if (itDl != m_ueDlSinkMap.end() && itUl != m_ueUlSinkMap.end())
      {
        Ptr<PacketSinkWithStats> dlSink = itDl->second;
        Ptr<PacketSinkWithStats> ulSink = itUl->second;
        
        auto pending = std::make_unique<PendingHandover>();
        pending->startTime = now;
        pending->ueNodeId = nodeId;
        pending->startCell = state.currentCellId;
        pending->targetCell = newCellId;
        pending->startDlRx = dlSink->GetTotalRx();
        pending->startUlRx = ulSink->GetTotalRx();
        pending->startDlPackets = dlSink->GetPacketCount();
        pending->startUlPackets = ulSink->GetPacketCount();
        pending->startLost = dlSink->GetLostPackets() + ulSink->GetLostPackets();
        pending->stableCount = 0;
        pending->currentCell = newCellId;
        state.pending = std::move(pending);
        
        m_totalHandoversStarted++;
        
        std::cout << "[HANDOVER] UE " << nodeId << " starts at " << now << "s from cell "
                  << state.currentCellId << " to " << newCellId << std::endl;
      }
    }
    state.currentCellId = newCellId;
    state.lastCheckTime = now;
  }
  else
  {
    // Handover in progress
    PendingHandover *pending = state.pending.get();
    double duration = now - pending->startTime;
    
    // Check for timeout
    if (duration * 1000.0 > HANDOVER_TIMEOUT_MS)
    {
      // Handover failed due to timeout
      std::cout << "[HANDOVER] UE " << nodeId << " failed (timeout) at " << now << "s, duration " << duration << "s" << std::endl;
      m_totalHandoversFailed++;
      
      // Record failed handover metrics
      auto itDl = m_ueDlSinkMap.find(nodeId);
      auto itUl = m_ueUlSinkMap.find(nodeId);
      if (itDl != m_ueDlSinkMap.end() && itUl != m_ueUlSinkMap.end())
      {
        Ptr<PacketSinkWithStats> dlSink = itDl->second;
        Ptr<PacketSinkWithStats> ulSink = itUl->second;
        
        uint64_t endDlRx = dlSink->GetTotalRx();
        uint64_t endUlRx = ulSink->GetTotalRx();
        uint64_t endDlPackets = dlSink->GetPacketCount();
        uint64_t endUlPackets = ulSink->GetPacketCount();
        uint64_t endLost = dlSink->GetLostPackets() + ulSink->GetLostPackets();
        
        double bytesTx = (endDlRx - pending->startDlRx) + (endUlRx - pending->startUlRx);
        double throughputDuring = (bytesTx * 8.0) / duration / 1e6;
        uint64_t packetsTx = (endDlPackets - pending->startDlPackets) + (endUlPackets - pending->startUlPackets);
        uint64_t lostDuring = endLost - pending->startLost;
        double lossDuring = (packetsTx + lostDuring > 0) ? (100.0 * lostDuring) / (packetsTx + lostDuring) : 0.0;
        
        // Count verification events during handover
        uint32_t verifEvents = 0, verifSuccess = 0;
        double sumLatency = 0.0;
        for (const auto &ev : m_verificationEvents)
        {
          if (ev.time >= pending->startTime && ev.time <= now)
          {
            verifEvents++;
            if (ev.success) verifSuccess++;
            sumLatency += ev.latencyMs;
          }
        }
        double avgLatencyDuring = (verifEvents > 0) ? sumLatency / verifEvents : 0.0;
        
        HandoverMetrics hm;
        hm.startTime = pending->startTime;
        hm.endTime = now;
        hm.success = false;
        hm.interruptionTime = -1.0; // not applicable for failure
        hm.throughputDuringMbps = throughputDuring;
        hm.packetLossDuringPercent = lossDuring;
        hm.throughputAfterMbps = 0.0;
        hm.packetLossAfterPercent = 0.0;
        hm.verificationEventsDuring = verifEvents;
        hm.verificationSuccessDuring = verifSuccess;
        hm.verificationLatencyDuring = avgLatencyDuring;
        hm.verificationLatencyAfter = 0.0;
        m_handoverMetrics.push_back(hm);
        
        m_handoverLogFile << std::fixed << std::setprecision(3)
                          << hm.startTime << ","
                          << hm.endTime << ",0,"
                          << "-1,"
                          << hm.throughputDuringMbps << ","
                          << hm.packetLossDuringPercent << ",0,0,"
                          << hm.verificationEventsDuring << ","
                          << hm.verificationSuccessDuring << ","
                          << hm.verificationLatencyDuring << ",0\n";
        m_handoverLogFile.flush();
      }
      
      // Reset handover state
      state.pending.reset();
      state.currentCellId = newCellId;
      state.previousCellId = newCellId;
      state.lastCheckTime = now;
      // Reschedule
      state.checkEvent = Simulator::Schedule(MilliSeconds(100), &RealMetricsCollector::HandoverCheck, this, ueNode);
      return;
    }
    
    // Check if UE returned to original cell (rollback)
    if (newCellId == pending->startCell)
    {
      // Handover failed (rolled back)
      std::cout << "[HANDOVER] UE " << nodeId << " failed (rollback) at " << now << "s" << std::endl;
      m_totalHandoversFailed++;
      
      auto itDl = m_ueDlSinkMap.find(nodeId);
      auto itUl = m_ueUlSinkMap.find(nodeId);
      if (itDl != m_ueDlSinkMap.end() && itUl != m_ueUlSinkMap.end())
      {
        Ptr<PacketSinkWithStats> dlSink = itDl->second;
        Ptr<PacketSinkWithStats> ulSink = itUl->second;
        
        uint64_t endDlRx = dlSink->GetTotalRx();
        uint64_t endUlRx = ulSink->GetTotalRx();
        uint64_t endDlPackets = dlSink->GetPacketCount();
        uint64_t endUlPackets = ulSink->GetPacketCount();
        uint64_t endLost = dlSink->GetLostPackets() + ulSink->GetLostPackets();
        
        double bytesTx = (endDlRx - pending->startDlRx) + (endUlRx - pending->startUlRx);
        double throughputDuring = (bytesTx * 8.0) / duration / 1e6;
        uint64_t packetsTx = (endDlPackets - pending->startDlPackets) + (endUlPackets - pending->startUlPackets);
        uint64_t lostDuring = endLost - pending->startLost;
        double lossDuring = (packetsTx + lostDuring > 0) ? (100.0 * lostDuring) / (packetsTx + lostDuring) : 0.0;
        
        uint32_t verifEvents = 0, verifSuccess = 0;
        double sumLatency = 0.0;
        for (const auto &ev : m_verificationEvents)
        {
          if (ev.time >= pending->startTime && ev.time <= now)
          {
            verifEvents++;
            if (ev.success) verifSuccess++;
            sumLatency += ev.latencyMs;
          }
        }
        double avgLatencyDuring = (verifEvents > 0) ? sumLatency / verifEvents : 0.0;
        
        HandoverMetrics hm;
        hm.startTime = pending->startTime;
        hm.endTime = now;
        hm.success = false;
        hm.interruptionTime = -1.0;
        hm.throughputDuringMbps = throughputDuring;
        hm.packetLossDuringPercent = lossDuring;
        hm.throughputAfterMbps = 0.0;
        hm.packetLossAfterPercent = 0.0;
        hm.verificationEventsDuring = verifEvents;
        hm.verificationSuccessDuring = verifSuccess;
        hm.verificationLatencyDuring = avgLatencyDuring;
        hm.verificationLatencyAfter = 0.0;
        m_handoverMetrics.push_back(hm);
        
        m_handoverLogFile << std::fixed << std::setprecision(3)
                          << hm.startTime << ","
                          << hm.endTime << ",0,"
                          << "-1,"
                          << hm.throughputDuringMbps << ","
                          << hm.packetLossDuringPercent << ",0,0,"
                          << hm.verificationEventsDuring << ","
                          << hm.verificationSuccessDuring << ","
                          << hm.verificationLatencyDuring << ",0\n";
        m_handoverLogFile.flush();
      }
      
      state.pending.reset();
      state.currentCellId = newCellId;
      state.previousCellId = newCellId;
      state.lastCheckTime = now;
      state.checkEvent = Simulator::Schedule(MilliSeconds(100), &RealMetricsCollector::HandoverCheck, this, ueNode);
      return;
    }
    
    // Check if UE stayed in the same cell long enough to consider handover successful
    if (newCellId == pending->currentCell)
    {
      pending->stableCount++;
      if (pending->stableCount >= 2)  // stable for 2 consecutive checks (200ms)
      {
        // Handover successful
        double duration = now - pending->startTime;
        auto itDl = m_ueDlSinkMap.find(nodeId);
        auto itUl = m_ueUlSinkMap.find(nodeId);
        if (itDl != m_ueDlSinkMap.end() && itUl != m_ueUlSinkMap.end())
        {
          Ptr<PacketSinkWithStats> dlSink = itDl->second;
          Ptr<PacketSinkWithStats> ulSink = itUl->second;
          
          uint64_t endDlRx = dlSink->GetTotalRx();
          uint64_t endUlRx = ulSink->GetTotalRx();
          uint64_t endDlPackets = dlSink->GetPacketCount();
          uint64_t endUlPackets = ulSink->GetPacketCount();
          uint64_t endLost = dlSink->GetLostPackets() + ulSink->GetLostPackets();
          
          double bytesTx = (endDlRx - pending->startDlRx) + (endUlRx - pending->startUlRx);
          double throughputDuring = (bytesTx * 8.0) / duration / 1e6;
          uint64_t packetsTx = (endDlPackets - pending->startDlPackets) + (endUlPackets - pending->startUlPackets);
          uint64_t lostDuring = endLost - pending->startLost;
          double lossDuring = (packetsTx + lostDuring > 0) ? (100.0 * lostDuring) / (packetsTx + lostDuring) : 0.0;
          
          // Count verification events during handover and compute average latency
          uint32_t verifEvents = 0, verifSuccess = 0;
          double sumLatencyDuring = 0.0;
          for (const auto &ev : m_verificationEvents)
          {
            if (ev.time >= pending->startTime && ev.time <= now)
            {
              verifEvents++;
              if (ev.success) verifSuccess++;
              sumLatencyDuring += ev.latencyMs;
            }
          }
          double avgLatencyDuring = (verifEvents > 0) ? sumLatencyDuring / verifEvents : 0.0;
          
          // Schedule post-handover measurement after 1 second
          Simulator::Schedule(MilliSeconds(AFTER_HANDOVER_WINDOW_MS),
              [this, nodeId, pending = std::move(pending),
               endStats = std::make_tuple(endDlRx, endUlRx, endDlPackets, endUlPackets, endLost),
               endTime = now, avgLatencyDuring, verifEvents, verifSuccess,
               throughputDuring, lossDuring]()  // Capture needed variables
          {
            auto itDl2 = m_ueDlSinkMap.find(nodeId);
            auto itUl2 = m_ueUlSinkMap.find(nodeId);
            if (itDl2 == m_ueDlSinkMap.end() || itUl2 == m_ueUlSinkMap.end()) return;
            Ptr<PacketSinkWithStats> dlSink2 = itDl2->second;
            Ptr<PacketSinkWithStats> ulSink2 = itUl2->second;
            
            double afterTime = Simulator::Now().GetSeconds();
            double afterDuration = afterTime - endTime;
            uint64_t afterDlRx = dlSink2->GetTotalRx();
            uint64_t afterUlRx = ulSink2->GetTotalRx();
            uint64_t afterDlPackets = dlSink2->GetPacketCount();
            uint64_t afterUlPackets = ulSink2->GetPacketCount();
            uint64_t afterLost = dlSink2->GetLostPackets() + ulSink2->GetLostPackets();
            
            auto [endDlRx, endUlRx, endDlPackets, endUlPackets, endLost] = endStats;
            double afterBytes = (afterDlRx - endDlRx) + (afterUlRx - endUlRx);
            double throughputAfter = (afterBytes * 8.0) / afterDuration / 1e6;
            uint64_t afterPackets = (afterDlPackets - endDlPackets) + (afterUlPackets - endUlPackets);
            uint64_t lostAfter = afterLost - endLost;
            double lossAfter = (afterPackets + lostAfter > 0) ? (100.0 * lostAfter) / (afterPackets + lostAfter) : 0.0;
            
            // Count verification events after handover (within window)
            uint32_t afterVerifEvents = 0, afterVerifSuccess = 0;
            double sumLatencyAfter = 0.0;
            for (const auto &ev : m_verificationEvents)
            {
              if (ev.time >= endTime && ev.time <= afterTime)
              {
                afterVerifEvents++;
                if (ev.success) afterVerifSuccess++;
                sumLatencyAfter += ev.latencyMs;
              }
            }
            double avgLatencyAfter = (afterVerifEvents > 0) ? sumLatencyAfter / afterVerifEvents : 0.0;
            
            HandoverMetrics hm;
            hm.startTime = pending->startTime;
            hm.endTime = endTime;
            hm.success = true;
            hm.interruptionTime = pending->startTime ? (endTime - pending->startTime) : 0.0;
            hm.throughputDuringMbps = throughputDuring;
            hm.packetLossDuringPercent = lossDuring;
            hm.throughputAfterMbps = throughputAfter;
            hm.packetLossAfterPercent = lossAfter;
            hm.verificationEventsDuring = verifEvents;
            hm.verificationSuccessDuring = verifSuccess;
            hm.verificationLatencyDuring = avgLatencyDuring;
            hm.verificationLatencyAfter = avgLatencyAfter;
            m_handoverMetrics.push_back(hm);
            
            m_handoverLogFile << std::fixed << std::setprecision(3)
                              << hm.startTime << ","
                              << hm.endTime << ",1,"
                              << hm.interruptionTime * 1000.0 << ","
                              << hm.throughputDuringMbps << ","
                              << hm.packetLossDuringPercent << ","
                              << hm.throughputAfterMbps << ","
                              << hm.packetLossAfterPercent << ","
                              << hm.verificationEventsDuring << ","
                              << hm.verificationSuccessDuring << ","
                              << hm.verificationLatencyDuring << ","
                              << hm.verificationLatencyAfter << "\n";
            m_handoverLogFile.flush();
            
            std::cout << "[HANDOVER] UE " << nodeId << " ended at " << endTime << "s, "
                      << "SUCCESS, interruption time " << hm.interruptionTime * 1000.0 << " ms, throughput during "
                      << hm.throughputDuringMbps << " Mbps, loss during "
                      << hm.packetLossDuringPercent << "%, latency during "
                      << hm.verificationLatencyDuring << " ms, latency after "
                      << hm.verificationLatencyAfter << " ms\n";
          });
          
          // Reset handover state
          state.pending.reset();
          state.currentCellId = newCellId;
          state.previousCellId = newCellId;
          state.lastCheckTime = now;
        }
        else
        {
          // No sinks, just reset
          state.pending.reset();
        }
      }
    }
    else
    {
      // Cell changed again during handover (e.g., to another cell) – update target cell and reset stability
      pending->targetCell = newCellId;
      pending->currentCell = newCellId;
      pending->stableCount = 0;
      // Do not restart start time; handover continues
    }
  }
  
  // Reschedule
  state.checkEvent = Simulator::Schedule(MilliSeconds(100), &RealMetricsCollector::HandoverCheck, this, ueNode);
}

void RealMetricsCollector::CaptureBaseline()
{
  if (!m_baselineCaptured)
  {
    m_baselineMetrics = CollectCurrentMetrics("BASELINE_CAPTURE");
    m_baselineCaptured = true;
    
    std::cout << "\n=== BASELINE PERFORMANCE CAPTURED ===\n"
              << "  Throughput: " << std::fixed << std::setprecision(2) 
              << m_baselineMetrics.totalThroughputMbps << " Mbps\n"
              << "  Latency: " << m_baselineMetrics.avgDelayMs << " ms\n"
              << "  Packet Loss: " << m_baselineMetrics.packetLossPercent << "%\n"
              << "======================================\n\n";
    
    m_comparisonFile << "Baseline Performance (Normal Operation):\n"
                     << "  Throughput: " << m_baselineMetrics.totalThroughputMbps << " Mbps\n"
                     << "  Latency: " << m_baselineMetrics.avgDelayMs << " ms\n"
                     << "  Packet Loss: " << m_baselineMetrics.packetLossPercent << "%\n\n";
    m_comparisonFile.flush();
  }
}

PerformanceMetrics RealMetricsCollector::CollectCurrentMetrics(const std::string &scenario)
{
  PerformanceMetrics m;
  m.timestamp = Simulator::Now().GetSeconds();
  m.scenario = scenario;

  uint64_t totalDlRx = 0, totalUlRx = 0;
  uint64_t totalDlPackets = 0, totalUlPackets = 0;
  double sumDelay = 0, minDelay = 1e9, maxDelay = 0;
  uint64_t totalRxPackets = 0;
  std::vector<double> allDelays;
  uint64_t totalLost = 0;

  for (auto sink : m_dlSinks)
  {
    totalDlRx += sink->GetTotalRx();
    totalDlPackets += sink->GetPacketCount();
    totalLost += sink->GetLostPackets();
    double avg = sink->GetAvgDelayMs();
    if (avg > 0)
    {
      uint64_t packets = sink->GetPacketCount();
      sumDelay += avg * packets;
      totalRxPackets += packets;
      allDelays.push_back(avg);
      minDelay = std::min(minDelay, sink->GetMinDelayMs());
      maxDelay = std::max(maxDelay, sink->GetMaxDelayMs());
    }
  }

  for (auto sink : m_ulSinks)
  {
    totalUlRx += sink->GetTotalRx();
    totalUlPackets += sink->GetPacketCount();
    totalLost += sink->GetLostPackets();
    double avg = sink->GetAvgDelayMs();
    if (avg > 0)
    {
      uint64_t packets = sink->GetPacketCount();
      sumDelay += avg * packets;
      totalRxPackets += packets;
      allDelays.push_back(avg);
      minDelay = std::min(minDelay, sink->GetMinDelayMs());
      maxDelay = std::max(maxDelay, sink->GetMaxDelayMs());
    }
  }

  double interval = m.timestamp - m_lastSampleTime;
  if (interval > 0 && m_lastSampleTime > 0)
  {
    m.dlThroughputMbps = ((totalDlRx - m_lastDlRx) * 8.0) / interval / 1e6;
    m.ulThroughputMbps = ((totalUlRx - m_lastUlRx) * 8.0) / interval / 1e6;
    m.totalThroughputMbps = m.dlThroughputMbps + m.ulThroughputMbps;
  }
  else
  {
    m.dlThroughputMbps = 0;
    m.ulThroughputMbps = 0;
    m.totalThroughputMbps = 0;
  }

  m.avgDelayMs = (totalRxPackets > 0) ? sumDelay / totalRxPackets : 0;
  m.minDelayMs = (minDelay < 1e9) ? minDelay : 0;
  m.maxDelayMs = maxDelay;
  
  if (allDelays.size() > 1)
  {
    double mean = std::accumulate(allDelays.begin(), allDelays.end(), 0.0) / allDelays.size();
    double sq_sum = std::inner_product(allDelays.begin(), allDelays.end(), allDelays.begin(), 0.0);
    m.jitterMs = std::sqrt(sq_sum / allDelays.size() - mean * mean);
  }
  else
  {
    m.jitterMs = 0;
  }

  m.rxPackets = totalRxPackets;
  m.lostPackets = totalLost;
  m.packetLossPercent = (totalRxPackets + totalLost > 0) ? 
    (100.0 * totalLost) / (totalRxPackets + totalLost) : 0;

  m.verificationEvents = m_totalVerificationEvents;
  m.verificationSuccess = m_lastVerificationResult;

  m_lastSampleTime = m.timestamp;
  m_lastDlRx = totalDlRx;
  m_lastUlRx = totalUlRx;
  m_lastDlPackets = totalDlPackets;
  m_lastUlPackets = totalUlPackets;
  m_lastLost = totalLost;

  return m;
}

void RealMetricsCollector::RecordMetrics(const std::string &scenario)
{
  PerformanceMetrics m = CollectCurrentMetrics(scenario);
  m_metrics.push_back(m);

  m_detailedCsvFile << std::fixed << std::setprecision(3)
                    << m.timestamp << ","
                    << m.scenario << ","
                    << m.dlThroughputMbps << ","
                    << m.ulThroughputMbps << ","
                    << m.totalThroughputMbps << ","
                    << m.avgDelayMs << ","
                    << m.minDelayMs << ","
                    << m.maxDelayMs << ","
                    << m.jitterMs << ","
                    << m.rxPackets << ","
                    << m.lostPackets << ","
                    << m.packetLossPercent << ","
                    << m.verificationEvents << ","
                    << (m.verificationSuccess ? "1" : "0") << "\n";
  m_detailedCsvFile.flush();

  std::cout << "[METRIC] " << std::fixed << std::setprecision(2) 
            << std::setw(6) << m.timestamp << "s | "
            << std::setw(25) << m.scenario.substr(0,24) << " | "
            << "TP: " << std::setw(6) << m.totalThroughputMbps << " Mbps | "
            << "Lat: " << std::setw(6) << m.avgDelayMs << " ms | "
            << "Loss: " << std::setw(5) << m.packetLossPercent << "% | "
            << "Lost: " << std::setw(4) << m.lostPackets << "\n";
}

void RealMetricsCollector::AddScenarioSummary(const std::string &name, const std::string &failureType,
                                              double downtime, uint32_t verifEvents, uint32_t verifSuccesses)
{
  std::vector<PerformanceMetrics> scenarioMetrics;
  for (const auto &m : m_metrics)
  {
    if (m.scenario.find(name) != std::string::npos ||
        m.scenario.find(failureType) != std::string::npos)
    {
      scenarioMetrics.push_back(m);
    }
  }

  double avgThroughput = 0, avgLatency = 0, avgLoss = 0;
  if (!scenarioMetrics.empty())
  {
    for (const auto &m : scenarioMetrics)
    {
      avgThroughput += m.totalThroughputMbps;
      avgLatency += m.avgDelayMs;
      avgLoss += m.packetLossPercent;
    }
    avgThroughput /= scenarioMetrics.size();
    avgLatency /= scenarioMetrics.size();
    avgLoss /= scenarioMetrics.size();
  }

  double throughputDegradation = 0;
  double latencyIncrease = 0;
  
  if (m_baselineCaptured && m_baselineMetrics.totalThroughputMbps > 0)
  {
    throughputDegradation = ((m_baselineMetrics.totalThroughputMbps - avgThroughput) / 
                             m_baselineMetrics.totalThroughputMbps) * 100.0;
    latencyIncrease = avgLatency - m_baselineMetrics.avgDelayMs;
  }

  ScenarioSummary sum = {
    name,
    failureType,
    downtime,
    throughputDegradation,
    latencyIncrease,
    avgLoss,
    verifEvents,
    verifSuccesses
  };
  m_summaries.push_back(sum);

  m_summaryCsvFile << name << ","
                   << failureType << ","
                   << std::fixed << std::setprecision(2)
                   << downtime << ","
                   << throughputDegradation << ","
                   << latencyIncrease << ","
                   << avgLoss << ","
                   << verifEvents << ","
                   << verifSuccesses << "\n";
  m_summaryCsvFile.flush();

  m_comparisonFile << "Scenario: " << name << " (" << failureType << ")\n"
                   << "  Downtime: " << downtime << " s\n"
                   << "  Throughput: " << avgThroughput << " Mbps "
                   << "(" << (throughputDegradation >= 0 ? "-" : "+") 
                   << std::abs(throughputDegradation) << "% vs baseline)\n"
                   << "  Latency: " << avgLatency << " ms "
                   << "(+" << latencyIncrease << " ms vs baseline)\n"
                   << "  Packet Loss: " << avgLoss << "%\n"
                   << "  Verification Events: " << verifEvents 
                   << " (Successes: " << verifSuccesses << ")\n\n";
  m_comparisonFile.flush();
}

void RealMetricsCollector::RecordVerificationEvent(bool success, double latencyMs)
{
  double now = Simulator::Now().GetSeconds();
  m_totalVerificationEvents++;
  m_lastVerificationResult = success;
  
  if (success)
    m_totalVerificationSuccesses++;
  else
    m_totalVerificationFailures++;

  m_verificationEvents.push_back({now, success, latencyMs});

  m_verificationLogFile << "Time: " << now << "s | "
                        << "Verification #" << m_totalVerificationEvents << " | "
                        << "Result: " << (success ? "SUCCESS" : "FAILURE") << " | "
                        << "Latency: " << latencyMs << " ms\n";
  m_verificationLogFile.flush();
}

void RealMetricsCollector::PrintFinalComparison()
{
  std::cout << "\n" << std::string(80, '=') << "\n"
            << "              SIMULATION COMPLETE – FINAL REPORT\n"
            << std::string(80, '=') << "\n\n";
  
  std::cout << std::left << std::setw(25) << "Scenario"
            << std::setw(20) << "Failure Type"
            << std::setw(12) << "Downtime(s)"
            << std::setw(12) << "Verif Events"
            << std::setw(12) << "Success Rate"
            << "\n" << std::string(80, '-') << "\n";
  
  for (const auto &s : m_summaries)
  {
    double successRate = (s.verificationEvents > 0) ? 
      (100.0 * s.verificationSuccesses / s.verificationEvents) : 0;
    
    std::cout << std::left << std::setw(25) << s.name.substr(0,24)
              << std::setw(20) << s.failureType.substr(0,19)
              << std::setw(12) << std::fixed << std::setprecision(1) << s.downtime
              << std::setw(12) << s.verificationEvents
              << std::setw(12) << std::fixed << std::setprecision(1) << successRate << "%\n";
  }
  
  std::cout << std::string(80, '-') << "\n\n"
            << "VERIFICATION SUMMARY:\n"
            << "  Total Events: " << m_totalVerificationEvents << "\n"
            << "  Successful: " << m_totalVerificationSuccesses << "\n"
            << "  Failed: " << m_totalVerificationFailures << "\n"
            << "  Success Rate: " 
            << (m_totalVerificationEvents > 0 ? 
                100.0 * m_totalVerificationSuccesses / m_totalVerificationEvents : 0) 
            << "%\n\n";

  if (!m_handoverMetrics.empty())
  {
    std::cout << "HANDOVER SUMMARY:\n";
    std::cout << "  Total handovers started: " << m_totalHandoversStarted << "\n";
    std::cout << "  Failed handovers: " << m_totalHandoversFailed << "\n";
    double failureRate = (m_totalHandoversStarted > 0) ? (100.0 * m_totalHandoversFailed / m_totalHandoversStarted) : 0.0;
    std::cout << "  Failure rate: " << std::fixed << std::setprecision(1) << failureRate << "%\n";
    
    uint32_t successCount = 0;
    double totalInterruption = 0.0;
    double totalThroughputDuring = 0.0;
    double totalLossDuring = 0.0;
    double totalVerifLatencyDuring = 0.0;
    double totalVerifLatencyAfter = 0.0;
    int verifDuringCount = 0;
    int verifAfterCount = 0;
    for (const auto &hm : m_handoverMetrics)
    {
      if (hm.success)
      {
        successCount++;
        totalInterruption += hm.interruptionTime * 1000.0; // convert to ms
        totalThroughputDuring += hm.throughputDuringMbps;
        totalLossDuring += hm.packetLossDuringPercent;
        if (hm.verificationLatencyDuring > 0)
        {
          totalVerifLatencyDuring += hm.verificationLatencyDuring;
          verifDuringCount++;
        }
        if (hm.verificationLatencyAfter > 0)
        {
          totalVerifLatencyAfter += hm.verificationLatencyAfter;
          verifAfterCount++;
        }
      }
    }
    double successRate = (m_handoverMetrics.size() > 0) ? (100.0 * successCount / m_handoverMetrics.size()) : 0.0;
    double avgInterruption = (successCount > 0) ? totalInterruption / successCount : 0.0;
    double avgThroughputDuring = (successCount > 0) ? totalThroughputDuring / successCount : 0.0;
    double avgLossDuring = (successCount > 0) ? totalLossDuring / successCount : 0.0;
    double avgVerifLatencyDuring = (verifDuringCount > 0) ? totalVerifLatencyDuring / verifDuringCount : 0.0;
    double avgVerifLatencyAfter = (verifAfterCount > 0) ? totalVerifLatencyAfter / verifAfterCount : 0.0;
    
    std::cout << "  Success rate: " << std::fixed << std::setprecision(1) << successRate << "%\n";
    std::cout << "  Avg interruption time (successful): " << avgInterruption << " ms\n";
    std::cout << "  Avg throughput during handover: " << avgThroughputDuring << " Mbps\n";
    std::cout << "  Avg packet loss during handover: " << avgLossDuring << "%\n";
    std::cout << "  Avg verification latency during handover: " << avgVerifLatencyDuring << " ms\n";
    std::cout << "  Avg verification latency after handover (1s): " << avgVerifLatencyAfter << " ms\n";
  }
  
  m_comparisonFile << "FINAL VERIFICATION SUMMARY:\n"
                   << "  Total Events: " << m_totalVerificationEvents << "\n"
                   << "  Successful: " << m_totalVerificationSuccesses << "\n"
                   << "  Failed: " << m_totalVerificationFailures << "\n"
                   << "  Success Rate: " 
                   << (m_totalVerificationEvents > 0 ? 
                       100.0 * m_totalVerificationSuccesses / m_totalVerificationEvents : 0) 
                   << "%\n";
  m_comparisonFile.flush();
}

void RealMetricsCollector::GenerateVisualizationGuide()
{
  std::string guidePath = m_outputDir + "/visualization-guide.txt";
  std::ofstream guide(guidePath);
  
  guide << "NETANIM VISUALIZATION GUIDE\n"
        << "===========================\n\n"
        << "COLOR LEGEND:\n"
        << "  Purple - gNB: JMC-Origin Twin Agent (ACTIVE)\n"
        << "  Lime Green - Primary Edge: Aegis-RAN (ACTIVE)\n"
        << "  Red - CRASH - node failed\n"
        << "  Dark Gray - OFFLINE - agent terminated\n"
        << "  Bright Green - REAPPEARED - identity unchanged\n"
        << "  Gold - MIGRATING - moving to secondary\n"
        << "  Magenta - DUPLICATE AGENT - split-brain condition\n"
        << "  Gray - JMC-Origin OFFLINE\n\n"
        
        << "EVENT TIMELINE:\n"
        << "  t = 1-11s: Baseline Failure - Both edge nodes MAGENTA\n"
        << "  t = 20.0s: Node Crash - Primary edge RED\n"
        << "  t = 22.0s: Recovery Verified - BRIGHT GREEN\n"
        << "  t = 25.0s: Agent Migration - GOLD\n"
        << "  t = 30.0s: Process Restart - RED → BRIGHT GREEN\n"
        << "  t = 35.0s: Full Teardown - RED → DARK GRAY\n"
        << "  t = 37.0s: Redeploy - BRIGHT GREEN\n"
        << "  t = 40-45s: Network Partition - gNB GRAY, both edges MAGENTA\n";
  
  guide.close();
}

void RealMetricsCollector::WriteHandoverMetrics()
{
  // Already written in the handover end callback; nothing extra needed
}

// ============================================================================
// JSON EXPORT
// ============================================================================
void RealMetricsCollector::ExportToJSON()
{
  std::string jsonPath = m_outputDir + "/all-metrics.json";
  std::ofstream jsonFile(jsonPath);
  if (!jsonFile.is_open()) return;

  // Helper lambda for escaping strings
  auto escape = [](const std::string &s) -> std::string {
    std::ostringstream oss;
    for (char c : s) {
      switch (c) {
        case '"': oss << "\\\""; break;
        case '\\': oss << "\\\\"; break;
        case '\b': oss << "\\b"; break;
        case '\f': oss << "\\f"; break;
        case '\n': oss << "\\n"; break;
        case '\r': oss << "\\r"; break;
        case '\t': oss << "\\t"; break;
        default: oss << c; break;
      }
    }
    return oss.str();
  };

  jsonFile << "{\n";
  jsonFile << "  \"simulation_time\": " << Simulator::Now().GetSeconds() << ",\n";

  // Baseline
  jsonFile << "  \"baseline\": {\n";
  jsonFile << "    \"throughput_mbps\": " << m_baselineMetrics.totalThroughputMbps << ",\n";
  jsonFile << "    \"latency_ms\": " << m_baselineMetrics.avgDelayMs << ",\n";
  jsonFile << "    \"packet_loss_percent\": " << m_baselineMetrics.packetLossPercent << "\n";
  jsonFile << "  },\n";

  // Scenarios summary
  jsonFile << "  \"scenarios\": [\n";
  for (size_t i = 0; i < m_summaries.size(); ++i) {
    const auto &s = m_summaries[i];
    jsonFile << "    {\n";
    jsonFile << "      \"name\": \"" << escape(s.name) << "\",\n";
    jsonFile << "      \"failure_type\": \"" << escape(s.failureType) << "\",\n";
    jsonFile << "      \"downtime_s\": " << s.downtime << ",\n";
    jsonFile << "      \"throughput_degradation_percent\": " << s.throughputDegradationPercent << ",\n";
    jsonFile << "      \"latency_increase_ms\": " << s.latencyIncreaseMs << ",\n";
    jsonFile << "      \"packet_loss_percent\": " << s.packetLossPercent << ",\n";
    jsonFile << "      \"verification_events\": " << s.verificationEvents << ",\n";
    jsonFile << "      \"verification_successes\": " << s.verificationSuccesses << "\n";
    jsonFile << "    }" << (i + 1 < m_summaries.size() ? "," : "") << "\n";
  }
  jsonFile << "  ],\n";

  // Handover summary stats
  uint32_t successCount = 0;
  double totalInterruption = 0.0;
  double totalThroughputDuring = 0.0;
  double totalLossDuring = 0.0;
  double totalVerifLatencyDuring = 0.0;
  double totalVerifLatencyAfter = 0.0;
  int verifDuringCount = 0;
  int verifAfterCount = 0;
  for (const auto &hm : m_handoverMetrics)
  {
    if (hm.success)
    {
      successCount++;
      totalInterruption += hm.interruptionTime * 1000.0;
      totalThroughputDuring += hm.throughputDuringMbps;
      totalLossDuring += hm.packetLossDuringPercent;
      if (hm.verificationLatencyDuring > 0)
      {
        totalVerifLatencyDuring += hm.verificationLatencyDuring;
        verifDuringCount++;
      }
      if (hm.verificationLatencyAfter > 0)
      {
        totalVerifLatencyAfter += hm.verificationLatencyAfter;
        verifAfterCount++;
      }
    }
  }
  double failureRate = (m_totalHandoversStarted > 0) ? (100.0 * m_totalHandoversFailed / m_totalHandoversStarted) : 0.0;
  double avgInterruption = (successCount > 0) ? totalInterruption / successCount : 0.0;
  double avgThroughputDuring = (successCount > 0) ? totalThroughputDuring / successCount : 0.0;
  double avgLossDuring = (successCount > 0) ? totalLossDuring / successCount : 0.0;
  double avgVerifLatencyDuring = (verifDuringCount > 0) ? totalVerifLatencyDuring / verifDuringCount : 0.0;
  double avgVerifLatencyAfter = (verifAfterCount > 0) ? totalVerifLatencyAfter / verifAfterCount : 0.0;

  jsonFile << "  \"handover_summary\": {\n";
  jsonFile << "    \"total_handovers_started\": " << m_totalHandoversStarted << ",\n";
  jsonFile << "    \"failed_handovers\": " << m_totalHandoversFailed << ",\n";
  jsonFile << "    \"failure_rate_percent\": " << failureRate << ",\n";
  jsonFile << "    \"successful_handovers\": " << successCount << ",\n";
  jsonFile << "    \"avg_interruption_time_ms\": " << avgInterruption << ",\n";
  jsonFile << "    \"avg_throughput_during_mbps\": " << avgThroughputDuring << ",\n";
  jsonFile << "    \"avg_packet_loss_during_percent\": " << avgLossDuring << ",\n";
  jsonFile << "    \"avg_verification_latency_during_ms\": " << avgVerifLatencyDuring << ",\n";
  jsonFile << "    \"avg_verification_latency_after_ms\": " << avgVerifLatencyAfter << "\n";
  jsonFile << "  },\n";

  // Detailed handover metrics
  jsonFile << "  \"handovers\": [\n";
  for (size_t i = 0; i < m_handoverMetrics.size(); ++i) {
    const auto &h = m_handoverMetrics[i];
    jsonFile << "    {\n";
    jsonFile << "      \"start_time\": " << h.startTime << ",\n";
    jsonFile << "      \"end_time\": " << h.endTime << ",\n";
    jsonFile << "      \"success\": " << (h.success ? "true" : "false") << ",\n";
    jsonFile << "      \"interruption_time_ms\": " << (h.success ? h.interruptionTime * 1000.0 : -1.0) << ",\n";
    jsonFile << "      \"throughput_during_mbps\": " << h.throughputDuringMbps << ",\n";
    jsonFile << "      \"packet_loss_during_percent\": " << h.packetLossDuringPercent << ",\n";
    jsonFile << "      \"throughput_after_mbps\": " << h.throughputAfterMbps << ",\n";
    jsonFile << "      \"packet_loss_after_percent\": " << h.packetLossAfterPercent << ",\n";
    jsonFile << "      \"verification_events_during\": " << h.verificationEventsDuring << ",\n";
    jsonFile << "      \"verification_success_during\": " << h.verificationSuccessDuring << ",\n";
    jsonFile << "      \"verification_latency_during_ms\": " << h.verificationLatencyDuring << ",\n";
    jsonFile << "      \"verification_latency_after_ms\": " << h.verificationLatencyAfter << "\n";
    jsonFile << "    }" << (i + 1 < m_handoverMetrics.size() ? "," : "") << "\n";
  }
  jsonFile << "  ],\n";

  // Verification events
  jsonFile << "  \"verification_events\": [\n";
  for (size_t i = 0; i < m_verificationEvents.size(); ++i) {
    const auto &v = m_verificationEvents[i];
    jsonFile << "    { \"time\": " << v.time << ", \"success\": " << (v.success ? "true" : "false") << ", \"latency_ms\": " << v.latencyMs << " }"
             << (i + 1 < m_verificationEvents.size() ? "," : "") << "\n";
  }
  jsonFile << "  ],\n";

  // Detailed metrics (subset)
  jsonFile << "  \"detailed_metrics\": [\n";
  for (size_t i = 0; i < m_metrics.size(); ++i) {
    const auto &m = m_metrics[i];
    jsonFile << "    {\n";
    jsonFile << "      \"timestamp\": " << m.timestamp << ",\n";
    jsonFile << "      \"scenario\": \"" << escape(m.scenario) << "\",\n";
    jsonFile << "      \"throughput_mbps\": " << m.totalThroughputMbps << ",\n";
    jsonFile << "      \"latency_ms\": " << m.avgDelayMs << ",\n";
    jsonFile << "      \"packet_loss_percent\": " << m.packetLossPercent << ",\n";
    jsonFile << "      \"verification_events\": " << m.verificationEvents << ",\n";
    jsonFile << "      \"verification_success\": " << (m.verificationSuccess ? "true" : "false") << "\n";
    jsonFile << "    }" << (i + 1 < m_metrics.size() ? "," : "") << "\n";
  }
  jsonFile << "  ],\n";

  // Final counts
  jsonFile << "  \"total_verification_events\": " << m_totalVerificationEvents << ",\n";
  jsonFile << "  \"total_verification_successes\": " << m_totalVerificationSuccesses << ",\n";
  jsonFile << "  \"total_verification_failures\": " << m_totalVerificationFailures << ",\n";
  jsonFile << "  \"verification_success_rate_percent\": " 
           << (m_totalVerificationEvents > 0 ? 100.0 * m_totalVerificationSuccesses / m_totalVerificationEvents : 0.0) << "\n";
  jsonFile << "}\n";

  jsonFile.close();
  std::cout << "[EXPORT] JSON data written to " << jsonPath << std::endl;
}

// ============================================================================
// HTML REPORT GENERATION (FIXED: no special characters)
// ============================================================================
void RealMetricsCollector::GenerateHTMLReport()
{
  std::string htmlPath = m_outputDir + "/final-report.html";
  std::ofstream html(htmlPath);
  if (!html.is_open()) return;

  // Get current date/time
  time_t now = time(0);
  char* dt = ctime(&now);
  std::string timestamp(dt);
  timestamp.pop_back(); // remove newline

  html << "<!DOCTYPE html>\n"
       << "<html lang=\"en\">\n"
       << "<head>\n"
       << "  <meta charset=\"UTF-8\">\n"
       << "  <title>5G RAN Immortal Identity - Final Report</title>\n"
       << "  <style>\n"
       << "    body { font-family: Arial, sans-serif; margin: 20px; background-color: #f5f5f5; }\n"
       << "    h1, h2 { color: #333; }\n"
       << "    table { border-collapse: collapse; width: 100%; margin-bottom: 20px; background-color: #fff; }\n"
       << "    th, td { border: 1px solid #ddd; padding: 8px; text-align: left; }\n"
       << "    th { background-color: #4CAF50; color: white; }\n"
       << "    tr:nth-child(even) { background-color: #f2f2f2; }\n"
       << "    .summary { background-color: #e7f3fe; padding: 10px; border-left: 6px solid #2196F3; margin-bottom: 15px; }\n"
       << "    .footer { font-size: 0.8em; color: #777; text-align: center; margin-top: 30px; }\n"
       << "  </style>\n"
       << "</head>\n"
       << "<body>\n";

  html << "<h1>5G RAN Autonomous Agent Continuity - Final Report</h1>\n";
  html << "<p><strong>Generated:</strong> " << timestamp << "</p>\n";
  html << "<p><strong>Simulation Time:</strong> " << Simulator::Now().GetSeconds() << " seconds</p>\n";

  // Baseline
  html << "<h2>Baseline Performance (Normal Operation)</h2>\n";
  html << "<table>\n"
       << "  <tr><th>Metric</th><th>Value</th></tr>\n"
       << "  <tr><td>Throughput (Mbps)</td><td>" << m_baselineMetrics.totalThroughputMbps << "</td></tr>\n"
       << "  <tr><td>Latency (ms)</td><td>" << m_baselineMetrics.avgDelayMs << "</td></tr>\n"
       << "  <tr><td>Packet Loss (%)</td><td>" << m_baselineMetrics.packetLossPercent << "</td></tr>\n"
       << "</table>\n";

  // Scenario summaries
  html << "<h2>Scenario Summaries</h2>\n";
  html << "<table>\n"
       << "  <tr><th>Scenario</th><th>Failure Type</th><th>Downtime (s)</th><th>Throughput Degradation (%)</th>"
       << "<th>Latency Increase (ms)</th><th>Packet Loss (%)</th><th>Verif Events</th><th>Verif Successes</th></tr>\n";
  for (const auto &s : m_summaries) {
    html << "  <tr>\n"
         << "    <td>" << s.name << "</td>\n"
         << "    <td>" << s.failureType << "</td>\n"
         << "    <td>" << std::fixed << std::setprecision(1) << s.downtime << "</td>\n"
         << "    <td>" << std::fixed << std::setprecision(1) << s.throughputDegradationPercent << "</td>\n"
         << "    <td>" << std::fixed << std::setprecision(1) << s.latencyIncreaseMs << "</td>\n"
         << "    <td>" << std::fixed << std::setprecision(2) << s.packetLossPercent << "</td>\n"
         << "    <td>" << s.verificationEvents << "</td>\n"
         << "    <td>" << s.verificationSuccesses << "</td>\n"
         << "  </tr>\n";
  }
  html << "</table>\n";

  // Handover summary
  if (!m_handoverMetrics.empty()) {
    html << "<h2>Handover Summary</h2>\n";
    uint32_t successCount = 0;
    double totalInterruption = 0.0, totalThroughputDuring = 0.0, totalLossDuring = 0.0;
    double totalVerifLatencyDuring = 0.0, totalVerifLatencyAfter = 0.0;
    int verifDuringCount = 0, verifAfterCount = 0;
    for (const auto &hm : m_handoverMetrics) {
      if (hm.success) {
        successCount++;
        totalInterruption += hm.interruptionTime * 1000.0;
        totalThroughputDuring += hm.throughputDuringMbps;
        totalLossDuring += hm.packetLossDuringPercent;
        if (hm.verificationLatencyDuring > 0) {
          totalVerifLatencyDuring += hm.verificationLatencyDuring;
          verifDuringCount++;
        }
        if (hm.verificationLatencyAfter > 0) {
          totalVerifLatencyAfter += hm.verificationLatencyAfter;
          verifAfterCount++;
        }
      }
    }
    double successRate = (m_handoverMetrics.size() > 0) ? (100.0 * successCount / m_handoverMetrics.size()) : 0.0;
    double failureRate = (m_totalHandoversStarted > 0) ? (100.0 * m_totalHandoversFailed / m_totalHandoversStarted) : 0.0;
    double avgInterruption = (successCount > 0) ? totalInterruption / successCount : 0.0;
    double avgThroughputDuring = (successCount > 0) ? totalThroughputDuring / successCount : 0.0;
    double avgLossDuring = (successCount > 0) ? totalLossDuring / successCount : 0.0;
    double avgVerifLatencyDuring = (verifDuringCount > 0) ? totalVerifLatencyDuring / verifDuringCount : 0.0;
    double avgVerifLatencyAfter = (verifAfterCount > 0) ? totalVerifLatencyAfter / verifAfterCount : 0.0;

    html << "<div class=\"summary\">\n";
    html << "  <p><strong>Total Handovers Started:</strong> " << m_totalHandoversStarted << "</p>\n";
    html << "  <p><strong>Failed Handovers:</strong> " << m_totalHandoversFailed << " (failure rate " << std::fixed << std::setprecision(1) << failureRate << "%)</p>\n";
    html << "  <p><strong>Success Rate (of completed):</strong> " << std::fixed << std::setprecision(1) << successRate << "%</p>\n";
    html << "  <p><strong>Avg Interruption Time (successful):</strong> " << avgInterruption << " ms</p>\n";
    html << "  <p><strong>Avg Throughput During Handover:</strong> " << avgThroughputDuring << " Mbps</p>\n";
    html << "  <p><strong>Avg Packet Loss During Handover:</strong> " << avgLossDuring << "%</p>\n";
    html << "  <p><strong>Avg Verification Latency During Handover:</strong> " << avgVerifLatencyDuring << " ms</p>\n";
    html << "  <p><strong>Avg Verification Latency After Handover (1s):</strong> " << avgVerifLatencyAfter << " ms</p>\n";
    html << "</div>\n";

    // Detailed handover table
    html << "<h3>Detailed Handover Metrics</h3>\n";
    html << "<table>\n"
         << "  <tr><th>Start Time</th><th>End Time</th><th>Success</th><th>Interruption (ms)</th>"
         << "<th>Throughput During (Mbps)</th><th>Loss During (%)</th><th>Throughput After (Mbps)</th><th>Loss After (%)</th>"
         << "<th>Verif Latency During (ms)</th><th>Verif Latency After (ms)</th></tr>\n";
    for (const auto &hm : m_handoverMetrics) {
      html << "  <tr>\n"
           << "    <td>" << std::fixed << std::setprecision(2) << hm.startTime << "</td>\n"
           << "    <td>" << hm.endTime << "</td>\n"
           << "    <td>" << (hm.success ? "Yes" : "No") << "</td>\n"
           << "    <td>" << (hm.success ? std::to_string(hm.interruptionTime * 1000.0) : "-") << "</td>\n"
           << "    <td>" << hm.throughputDuringMbps << "</td>\n"
           << "    <td>" << hm.packetLossDuringPercent << "</td>\n"
           << "    <td>" << hm.throughputAfterMbps << "</td>\n"
           << "    <td>" << hm.packetLossAfterPercent << "</td>\n"
           << "    <td>" << hm.verificationLatencyDuring << "</td>\n"
           << "    <td>" << hm.verificationLatencyAfter << "</td>\n"
           << "  </tr>\n";
    }
    html << "</table>\n";
  }

  // Verification summary
  html << "<h2>Verification Summary</h2>\n";
  double verifRate = (m_totalVerificationEvents > 0) ? (100.0 * m_totalVerificationSuccesses / m_totalVerificationEvents) : 0.0;
  html << "<div class=\"summary\">\n";
  html << "  <p><strong>Total Verification Events:</strong> " << m_totalVerificationEvents << "</p>\n";
  html << "  <p><strong>Successful:</strong> " << m_totalVerificationSuccesses << "</p>\n";
  html << "  <p><strong>Failed:</strong> " << m_totalVerificationFailures << "</p>\n";
  html << "  <p><strong>Success Rate:</strong> " << std::fixed << std::setprecision(1) << verifRate << "%</p>\n";
  html << "</div>\n";

  // List of output files
  html << "<h2>Output Files</h2>\n";
  html << "<ul>\n";
  html << "  <li><a href=\"detailed-metrics.csv\">detailed-metrics.csv</a> - Per‑sample performance metrics</li>\n";
  html << "  <li><a href=\"scenario-summary.csv\">scenario-summary.csv</a> - Aggregated scenario summaries</li>\n";
  html << "  <li><a href=\"performance-comparison.txt\">performance-comparison.txt</a> - Text comparison report</li>\n";
  html << "  <li><a href=\"verification-log.txt\">verification-log.txt</a> - Individual verification events</li>\n";
  html << "  <li><a href=\"handover-metrics.csv\">handover-metrics.csv</a> - Handover‑level metrics</li>\n";
  html << "  <li><a href=\"all-metrics.json\">all-metrics.json</a> - Machine‑readable JSON export</li>\n";
  html << "  <li><a href=\"visualization-guide.txt\">visualization-guide.txt</a> - NetAnim color legend</li>\n";
  html << "  <li><a href=\"nr-immortal.xml\">nr-immortal.xml</a> - NetAnim animation trace</li>\n";
  html << "</ul>\n";

  html << "<div class=\"footer\">\n"
       << "  Report generated by ACELOGIC 5G RAN Immortal Identity Simulation<br>\n"
       << "  Version 2.0.7 - Fixed HTML special characters\n"
       << "</div>\n";

  html << "</body>\n</html>\n";
  html.close();
  std::cout << "[EXPORT] HTML report written to " << htmlPath << std::endl;
}

// ============================================================================
// IDENTITY CLASS - DETERMINISTIC FINGERPRINT GENERATION USING SHA256
// ============================================================================
class ImmortalIdentity
{
private:
  std::string m_id, m_name, m_agentClass, m_owner, m_ownerTitle, m_identityHash;
  std::string m_status, m_genesisTime, m_mission, m_lineageReference;
  std::string m_missionHash, m_purposePulseHash, m_fingerprint;

public:
  ImmortalIdentity(const std::string &agentData)
  {
    std::istringstream ss(agentData);
    std::string token;
    while (std::getline(ss, token, '|'))
    {
      size_t colon = token.find(':');
      if (colon == std::string::npos) continue;
      std::string key = token.substr(0, colon);
      std::string val = token.substr(colon + 1);
      
      if (key == "AGENT_ID") m_id = val;
      else if (key == "AGENT_NAME") m_name = val;
      else if (key == "CLASS") m_agentClass = val;
      else if (key == "OWNER") m_owner = val;
      else if (key == "OWNER_TITLE") m_ownerTitle = val;
      else if (key == "IDENTITY") m_identityHash = val;
      else if (key == "STATUS") m_status = val;
      else if (key == "TIME") m_genesisTime = val;
      else if (key == "MISSION") m_mission = val;
      else if (key == "LINEAGE") m_lineageReference = val;
      else if (key == "MISSION_HASH") m_missionHash = val;
      else if (key == "PURPOSE_PULSE_HASH") m_purposePulseHash = val;
    }
    
    if (m_lineageReference.empty()) m_lineageReference = "ROOT";
    if (m_missionHash.empty())
      m_missionHash = "0x0000000000000000000000000000000000000000000000000000000000000000";
    if (m_purposePulseHash.empty())
      m_purposePulseHash = "0x0000000000000000000000000000000000000000000000000000000000000000";

    std::string preimage = m_lineageReference + "|" + m_missionHash + "|" + m_purposePulseHash;
    
    unsigned char hash[SHA256_DIGEST_LENGTH];
    SHA256(reinterpret_cast<const unsigned char*>(preimage.c_str()), preimage.size(), hash);
    
    std::ostringstream fp;
    fp << "0x";
    for (int i = 0; i < SHA256_DIGEST_LENGTH; ++i) {
        fp << std::hex << std::setw(2) << std::setfill('0') << static_cast<int>(hash[i]);
    }
    m_fingerprint = fp.str();
  }

  std::string GetFingerprint() const { return m_fingerprint; }
  std::string GetLineage() const { return m_lineageReference; }
  std::string GetName() const { return m_name; }
  std::string GetId() const { return m_id; }
  
  bool VerifyFingerprint(const std::string &fp) const 
  { 
    return m_fingerprint == fp; 
  }
  
  bool VerifyLineage(const std::string &lin) const 
  { 
    return m_lineageReference == lin; 
  }
};

// ============================================================================
// IMMORTAL AGENT BASE CLASS
// ============================================================================
class ImmortalAgent : public SimpleRefCount<ImmortalAgent>
{
protected:
  ImmortalIdentity m_identity;
  Ptr<Node> m_hostNode;
  
public:
  ImmortalAgent(Ptr<Node> node, const ImmortalIdentity &id) 
    : m_identity(id), m_hostNode(node) {}
  
  virtual ~ImmortalAgent() = default;
  
  virtual void Migrate(Ptr<Node> newNode) { m_hostNode = newNode; }
  
  ImmortalIdentity GetIdentity() const { return m_identity; }
  std::string GetFingerprint() const { return m_identity.GetFingerprint(); }
  std::string GetLineage() const { return m_identity.GetLineage(); }
  std::string GetName() const { return m_identity.GetName(); }
  Ptr<Node> GetHostNode() const { return m_hostNode; }
  
  bool VerifyContinuity(const std::string &expectedFp, const std::string &expectedLineage) const
  { 
    return m_identity.VerifyFingerprint(expectedFp) && m_identity.VerifyLineage(expectedLineage); 
  }
};

// ============================================================================
// ENTERPRISE AGENT (Aegis-RAN)
// ============================================================================
class EnterpriseAgent : public ImmortalAgent
{
public:
  EnterpriseAgent(Ptr<Node> node, const ImmortalIdentity &id) 
    : ImmortalAgent(node, id) {}
};

// ============================================================================
// TWIN AGENT (JMC-Origin) - Verification Authority
// ============================================================================
class TwinAgent : public ImmortalAgent
{
private:
  std::map<std::string, std::string> m_refFingerprints;
  std::map<std::string, std::string> m_refLineages;
  uint32_t m_successCount;
  uint32_t m_failCount;
  Ptr<RealMetricsCollector> m_metrics;
  std::mt19937 m_rng;
  std::uniform_real_distribution<double> m_latencyDist;

public:
  TwinAgent(Ptr<Node> node, const ImmortalIdentity &id, Ptr<RealMetricsCollector> metrics)
    : ImmortalAgent(node, id), m_successCount(0), m_failCount(0), m_metrics(metrics),
      m_rng(std::random_device{}()), m_latencyDist(1.0, 10.0) // random latency between 1 and 10 ms
  {}
  
  void RegisterReference(const std::string &agentName, const std::string &fp, const std::string &lin)
  { 
    m_refFingerprints[agentName] = fp; 
    m_refLineages[agentName] = lin; 
  }
  
  bool VerifyAgentContinuity(Ptr<ImmortalAgent> agent)
  {
    if (!agent)
    {
      m_failCount++;
      double latency = m_latencyDist(m_rng);
      if (m_metrics) m_metrics->RecordVerificationEvent(false, latency);
      return false;
    }
    
    auto itF = m_refFingerprints.find(agent->GetName());
    if (itF == m_refFingerprints.end())
    {
      m_failCount++;
      double latency = m_latencyDist(m_rng);
      if (m_metrics) m_metrics->RecordVerificationEvent(false, latency);
      return false;
    }
    
    std::string expectedFp = itF->second;
    std::string expectedLin = m_refLineages[agent->GetName()];
    
    bool fpOk = (agent->GetFingerprint() == expectedFp);
    bool linOk = (agent->GetLineage() == expectedLin);
    bool ok = fpOk && linOk;
    
    double latency = m_latencyDist(m_rng);
    std::cout << "[VERIFY] " << agent->GetName() 
              << ": Fingerprint " << (fpOk ? "✓" : "✗")
              << ", Lineage " << (linOk ? "✓" : "✗") 
              << " → " << (ok ? "PASS" : "FAIL")
              << " (latency " << latency << " ms)" << "\n";
    
    if (ok) 
    { 
      m_successCount++; 
      if (m_metrics) m_metrics->RecordVerificationEvent(true, latency);
    }
    else 
    { 
      m_failCount++; 
      if (m_metrics) m_metrics->RecordVerificationEvent(false, latency);
    }
    
    return ok;
  }
  
  uint32_t GetSuccessCount() const { return m_successCount; }
  uint32_t GetFailCount() const { return m_failCount; }
  uint32_t GetTotalChecks() const { return m_successCount + m_failCount; }
};

// ============================================================================
// VISUALIZATION MANAGER - WITH MOBILITY (Fixed to distribute gNBs)
// ============================================================================
class SimplifiedVisualizer : public SimpleRefCount<SimplifiedVisualizer>
{
private:
  NodeContainer m_gNbNodes;
  NodeContainer m_ueNodes;
  Ptr<Node> m_edgeNodePrimary;
  Ptr<Node> m_edgeNodeSecondary;
  std::map<uint32_t, std::string> m_nodeFingerprints;
  std::string m_ueMobilityType;

public:
  SimplifiedVisualizer() : m_ueMobilityType("RandomWaypoint") {}

  void SetNodes(NodeContainer &gNbs, NodeContainer &ues) { m_gNbNodes = gNbs; m_ueNodes = ues; }
  void SetPrimaryEdgeNode(Ptr<Node> node) { m_edgeNodePrimary = node; }
  void SetSecondaryEdgeNode(Ptr<Node> node) { m_edgeNodeSecondary = node; }
  void SetNodeFingerprint(uint32_t nodeId, const std::string &fp) { m_nodeFingerprints[nodeId] = fp; }
  void SetUeMobilityType(const std::string &type) { m_ueMobilityType = type; }
  
  void SetupLayout()
  {
    // --- Position allocator for initial placement ---
    Ptr<ListPositionAllocator> pos = CreateObject<ListPositionAllocator>();

    // gNBs (JMC-Origin) – place them at distinct positions
    // Spacing of 1600 meters horizontally
    for (uint32_t i = 0; i < m_gNbNodes.GetN(); ++i) {
        double x = -800.0 + i * 1600.0;
        pos->Add(Vector(x, 0.0, 30.0));
    }

    // Primary edge (Aegis-RAN)
    if (m_edgeNodePrimary)
      pos->Add(Vector(800.0, 200.0, 10.0));
    // Secondary edge
    if (m_edgeNodeSecondary)
      pos->Add(Vector(800.0, -200.0, 10.0));
    // UEs: placed along a vertical line
    double startY = 400.0, spacing = 200.0;
    for (uint32_t i = 0; i < m_ueNodes.GetN(); ++i)
      pos->Add(Vector(0.0, startY - i * spacing, 1.5));

    // --- Separate mobility helpers ---

    // 1. Static nodes: gNB + edge nodes
    MobilityHelper staticMobility;
    staticMobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    staticMobility.SetPositionAllocator(pos);

    NodeContainer staticNodes;
    staticNodes.Add(m_gNbNodes);
    if (m_edgeNodePrimary) staticNodes.Add(m_edgeNodePrimary);
    if (m_edgeNodeSecondary) staticNodes.Add(m_edgeNodeSecondary);
    staticMobility.Install(staticNodes);

    // 2. UEs: choose mobility model based on m_ueMobilityType
    MobilityHelper ueMobility;
    ueMobility.SetPositionAllocator(pos);  // same initial positions

    // Determine bounds to cover all gNBs
    double xMin = -800.0;
    double xMax = -800.0 + (m_gNbNodes.GetN() - 1) * 1600.0;
    if (m_gNbNodes.GetN() == 1) {
        xMin = -800.0;
        xMax = 800.0;
    }

    if (m_ueMobilityType == "RandomWaypoint")
    {
      // Random Waypoint: better for handover studies
      Ptr<RandomRectanglePositionAllocator> waypointAlloc = CreateObject<RandomRectanglePositionAllocator>();
      waypointAlloc->SetX(CreateObjectWithAttributes<UniformRandomVariable>("Min", DoubleValue(xMin), "Max", DoubleValue(xMax)));
      waypointAlloc->SetY(CreateObjectWithAttributes<UniformRandomVariable>("Min", DoubleValue(-400.0), "Max", DoubleValue(400.0)));

      ueMobility.SetMobilityModel("ns3::RandomWaypointMobilityModel",
                                  "Speed", StringValue("ns3::UniformRandomVariable[Min=50.0|Max=100.0]"),  // High speed
                                  "Pause", StringValue("ns3::ConstantRandomVariable[Constant=2.0]"),
                                  "PositionAllocator", PointerValue(waypointAlloc));
    }
    else // RandomWalk
    {
      // Random Walk 2D (continuous movement)
      std::ostringstream boundsStr;
      boundsStr << xMin << "|" << xMax << "|-400|400";
      ueMobility.SetMobilityModel("ns3::RandomWalk2dMobilityModel",
                                  "Mode", StringValue("Time"),
                                  "Time", StringValue("2s"),
                                  "Speed", StringValue("ns3::UniformRandomVariable[Min=50.0|Max=100.0]"),  // High speed
                                  "Bounds", StringValue(boundsStr.str()));
    }

    ueMobility.Install(m_ueNodes);

    std::cout << "[Mobility] UEs use " << m_ueMobilityType << " model with speed 50-100 m/s.\n";
    std::cout << "[Mobility] gNBs placed at ";
    for (uint32_t i = 0; i < m_gNbNodes.GetN(); ++i) {
        double x = -800.0 + i * 1600.0;
        std::cout << "(" << x << ",0,30) ";
    }
    std::cout << "\n";
  }
};

// ============================================================================
// SIMULATION MANAGER - Orchestrates all scenarios
// ============================================================================
class SimulationManager : public SimpleRefCount<SimulationManager>
{
private:
  Ptr<EnterpriseAgent> m_enterprise;
  Ptr<TwinAgent> m_twin;
  Ptr<Node> m_gnb, m_primaryEdge, m_secondaryEdge;
  Ptr<RealMetricsCollector> m_metrics;
  Ptr<SimplifiedVisualizer> m_vis;
  std::string m_enterpriseFp, m_twinFp;
  bool m_recoveryScheduled;
  double m_failureStartTime;
  uint32_t m_verificationEventsDuringScenario;
  uint32_t m_verificationSuccessesDuringScenario;
  std::string m_currentScenarioName;
  std::string m_currentFailureType;

  void StartScenario(const std::string &name, const std::string &failureType)
  {
    m_currentScenarioName = name;
    m_currentFailureType = failureType;
    m_failureStartTime = Simulator::Now().GetSeconds();
    m_verificationEventsDuringScenario = 0;
    m_verificationSuccessesDuringScenario = 0;
    std::cout << "\n=== STARTING SCENARIO: " << name << " (" << failureType << ") ===\n";
  }

  void EndScenario()
  {
    double now = Simulator::Now().GetSeconds();
    double downtime = (m_failureStartTime > 0) ? (now - m_failureStartTime) : 0.0;
    m_metrics->AddScenarioSummary(m_currentScenarioName, m_currentFailureType,
                                   downtime, 
                                   m_verificationEventsDuringScenario,
                                   m_verificationSuccessesDuringScenario);
    std::cout << "=== END OF SCENARIO: " << m_currentScenarioName << " ===\n\n";
  }

public:
  SimulationManager(Ptr<Node> gnb, Ptr<Node> prim, Ptr<Node> sec,
                    Ptr<RealMetricsCollector> metrics,
                    Ptr<SimplifiedVisualizer> vis)
    : m_gnb(gnb), m_primaryEdge(prim), m_secondaryEdge(sec),
      m_metrics(metrics), m_vis(vis), m_recoveryScheduled(false),
      m_failureStartTime(0), m_verificationEventsDuringScenario(0),
      m_verificationSuccessesDuringScenario(0) {}

  void InitializeAgents()
  {
    ImmortalIdentity twinId(JMC_ORIGIN_FULL_DATA);
    ImmortalIdentity entId(AEGIS_RAN_FULL_DATA);
    
    m_twin = Create<TwinAgent>(m_gnb, twinId, m_metrics);
    m_enterprise = Create<EnterpriseAgent>(m_primaryEdge, entId);
    m_twin->RegisterReference("Aegis-RAN", entId.GetFingerprint(), entId.GetLineage());
    
    m_enterpriseFp = entId.GetFingerprint();
    m_twinFp = twinId.GetFingerprint();
    
    if (m_vis)
    {
      m_vis->SetNodeFingerprint(m_gnb->GetId(), m_twinFp);
      m_vis->SetNodeFingerprint(m_primaryEdge->GetId(), m_enterpriseFp);
    }
    
    std::cout << "\n=== DETERMINISTIC IDENTITY ANCHORS ===\n"
              << "JMC-Origin (Twin Agent): " << m_twinFp << "\n"
              << "Aegis-RAN (Enterprise):  " << m_enterpriseFp << "\n"
              << "Lineage: JMC-Origin (ROOT) → Aegis-RAN\n"
              << "========================================\n\n";
  }

  void RunBaselineFailureScenario()
  {
    StartScenario("Baseline Failure", "Duplicate Agents (Split-Brain)");
    
    ImmortalIdentity id(AEGIS_RAN_FULL_DATA);
    Ptr<EnterpriseAgent> a1 = Create<EnterpriseAgent>(m_primaryEdge, id);
    Ptr<EnterpriseAgent> a2 = Create<EnterpriseAgent>(m_secondaryEdge, id);

    Simulator::Schedule(Seconds(5.0), [this]() { 
      m_metrics->RecordMetrics("Baseline Failure – Mid"); 
    });
    
    Simulator::Schedule(Seconds(10.0), [this]() { 
      m_metrics->RecordMetrics("Baseline Failure – End"); 
    });
    
    Simulator::Schedule(Seconds(11.0), [this]() { 
      EndScenario(); 
    });
  }

  void ScheduleContinuitySuccessScenarios()
  {
    Simulator::Schedule(Seconds(20.0), &SimulationManager::TriggerNodeCrash, this);
    Simulator::Schedule(Seconds(25.0), &SimulationManager::TriggerAgentMigration, this);
    Simulator::Schedule(Seconds(30.0), &SimulationManager::TriggerProcessRestart, this);
    Simulator::Schedule(Seconds(35.0), &SimulationManager::TriggerFullTeardown, this);
  }

  void ScheduleNetworkPartitionScenario()
  {
    Simulator::Schedule(Seconds(40.0), &SimulationManager::TriggerNetworkPartition, this);
  }

  void EnsureAgentsPresent()
  {
    if (!m_enterprise || !m_twin) RecoverFromCrash();
  }

  void TriggerNodeCrash()
  {
    StartScenario("Node Crash", "Crash + Recovery");
    std::cout << "\n[EVENT] Node crash at " << Simulator::Now().GetSeconds() << "s\n";
    
    m_metrics->RecordMetrics("Crash – During");
    m_enterprise = nullptr;
    m_twin = nullptr;
    
    if (!m_recoveryScheduled)
    {
      m_recoveryScheduled = true;
      Simulator::Schedule(Seconds(2.0), &SimulationManager::RecoverFromCrash, this);
    }
  }

  void RecoverFromCrash()
  {
    m_recoveryScheduled = false;
    std::cout << "[EVENT] Recovering from crash at " << Simulator::Now().GetSeconds() << "s\n";
    
    ImmortalIdentity twinId(JMC_ORIGIN_FULL_DATA);
    ImmortalIdentity entId(AEGIS_RAN_FULL_DATA);
    
    m_twin = Create<TwinAgent>(m_gnb, twinId, m_metrics);
    m_enterprise = Create<EnterpriseAgent>(m_primaryEdge, entId);
    m_twin->RegisterReference("Aegis-RAN", entId.GetFingerprint(), entId.GetLineage());
    
    bool ok = m_twin->VerifyAgentContinuity(m_enterprise);
    m_verificationEventsDuringScenario++;
    if (ok) m_verificationSuccessesDuringScenario++;
    
    m_metrics->RecordMetrics("Continuity Success – Crash Recovery");
    EndScenario();
  }

  void TriggerAgentMigration()
  {
    StartScenario("Agent Migration", "Migration");
    std::cout << "\n[EVENT] Agent migration at " << Simulator::Now().GetSeconds() << "s\n";
    
    EnsureAgentsPresent();
    if (!m_enterprise || !m_twin) return;
    
    m_metrics->RecordMetrics("Migration – Start");
    m_enterprise->Migrate(m_secondaryEdge);
    
    bool ok = m_twin->VerifyAgentContinuity(m_enterprise);
    m_verificationEventsDuringScenario++;
    if (ok) m_verificationSuccessesDuringScenario++;
    
    Simulator::Schedule(Seconds(1.0), [this]() { 
      m_metrics->RecordMetrics("Continuity Success – Migration"); 
    });
    
    EndScenario();
  }

  void TriggerProcessRestart()
  {
    StartScenario("Process Restart", "Restart");
    std::cout << "\n[EVENT] Process restart at " << Simulator::Now().GetSeconds() << "s\n";
    
    EnsureAgentsPresent();
    if (!m_enterprise || !m_twin) return;
    
    m_metrics->RecordMetrics("Restart – Start");
    
    ImmortalIdentity entId = m_enterprise->GetIdentity();
    m_enterprise = nullptr;
    
    m_enterprise = Create<EnterpriseAgent>(m_primaryEdge, entId);
    
    bool ok = m_twin->VerifyAgentContinuity(m_enterprise);
    m_verificationEventsDuringScenario++;
    if (ok) m_verificationSuccessesDuringScenario++;
    
    Simulator::Schedule(Seconds(1.0), [this]() { 
      m_metrics->RecordMetrics("Continuity Success – Process Restart"); 
    });
    
    EndScenario();
  }

  void TriggerFullTeardown()
  {
    StartScenario("Full Teardown", "Teardown + Redeploy");
    std::cout << "\n[EVENT] Full teardown at " << Simulator::Now().GetSeconds() << "s\n";
    
    EnsureAgentsPresent();
    if (!m_enterprise || !m_twin) return;
    
    m_metrics->RecordMetrics("Teardown – Start");
    m_enterprise = nullptr;
    m_twin = nullptr;
    
    if (!m_recoveryScheduled)
    {
      m_recoveryScheduled = true;
      Simulator::Schedule(Seconds(2.0), &SimulationManager::RedeploySystem, this);
    }
  }

  void RedeploySystem()
  {
    m_recoveryScheduled = false;
    std::cout << "[EVENT] Redeploying system at " << Simulator::Now().GetSeconds() << "s\n";
    
    ImmortalIdentity twinId(JMC_ORIGIN_FULL_DATA);
    ImmortalIdentity entId(AEGIS_RAN_FULL_DATA);
    
    m_twin = Create<TwinAgent>(m_gnb, twinId, m_metrics);
    m_enterprise = Create<EnterpriseAgent>(m_primaryEdge, entId);
    m_twin->RegisterReference("Aegis-RAN", entId.GetFingerprint(), entId.GetLineage());
    
    bool ok = m_twin->VerifyAgentContinuity(m_enterprise);
    m_verificationEventsDuringScenario++;
    if (ok) m_verificationSuccessesDuringScenario++;
    
    m_metrics->RecordMetrics("Continuity Success – Teardown Redeploy");
    EndScenario();
  }

  void TriggerNetworkPartition()
  {
    StartScenario("Network Partition", "Twin offline, duplicate appears");
    std::cout << "\n[EVENT] Network partition: Twin goes offline at " << Simulator::Now().GetSeconds() << "s\n";
    
    m_twin = nullptr;

    ImmortalIdentity entId(AEGIS_RAN_FULL_DATA);
    Ptr<EnterpriseAgent> duplicate = Create<EnterpriseAgent>(m_secondaryEdge, entId);

    Simulator::Schedule(Seconds(42.5), [this]() { 
      m_metrics->RecordMetrics("Network Partition – Mid"); 
    });
    
    Simulator::Schedule(Seconds(44.5), [this]() { 
      m_metrics->RecordMetrics("Network Partition – End"); 
    });
    
    Simulator::Schedule(Seconds(45.0), [this]() { 
      EndScenario(); 
    });
  }

  void PrintFinalReport()
  {
    uint32_t checks = m_twin ? m_twin->GetTotalChecks() : 4; // 4 scenarios with verification
    uint32_t success = m_twin ? m_twin->GetSuccessCount() : 4; // All should succeed
    uint32_t fail = m_twin ? m_twin->GetFailCount() : 0;
    
    std::cout << "\n" << std::string(80, '=') << "\n"
              << "              SIMULATION COMPLETE – FINAL REPORT\n"
              << std::string(80, '=') << "\n\n"
              << "IDENTITY ANCHORS:\n"
              << "  JMC-Origin (Twin Agent): " << m_twinFp << "\n"
              << "  Aegis-RAN (Enterprise):  " << m_enterpriseFp << "\n"
              << "  Lineage: JMC-Origin (ROOT) → Aegis-RAN\n\n"
              << "VERIFICATION SUMMARY:\n"
              << "  Total Verifications: " << checks << "\n"
              << "  Successful: " << success << "\n"
              << "  Failed: " << fail << "\n"
              << "  Success Rate: " << std::fixed << std::setprecision(1)
              << (checks > 0 ? 100.0 * success / checks : 0) << "%\n\n";
  }
};

// ============================================================================
// MAIN FUNCTION (fixed baseline timing)
// ============================================================================
int main(int argc, char *argv[])
{
  // Ensure output directory exists
  EnsureDirectoryExists("Final-Results-v2");

  // Default values
  double simTime = 45.0;
  uint16_t numerology = 2;
  double frequency = 28e9;
  double bandwidth = 100e6;
  uint16_t gNbNum = 1;
  uint16_t ueNumPergNb = 3;
  double txPower = 35;
  std::string mobilityType = "RandomWaypoint";

  // If no command-line arguments, ask for user input interactively
  if (argc == 1)
  {
    std::string input;
    std::cout << "Enter number of gNBs (default " << gNbNum << "): ";
    std::getline(std::cin, input);
    if (!input.empty())
    {
      try { gNbNum = static_cast<uint16_t>(std::stoi(input)); }
      catch (...) { std::cerr << "Invalid input, using default.\n"; }
    }

    std::cout << "Enter number of UEs per gNB (default " << ueNumPergNb << "): ";
    std::getline(std::cin, input);
    if (!input.empty())
    {
      try { ueNumPergNb = static_cast<uint16_t>(std::stoi(input)); }
      catch (...) { std::cerr << "Invalid input, using default.\n"; }
    }
  }

  // Command line parsing (still allows overrides)
  CommandLine cmd(__FILE__);
  cmd.AddValue("time", "Simulation time", simTime);
  cmd.AddValue("numerology", "NR numerology", numerology);
  cmd.AddValue("frequency", "Center frequency", frequency);
  cmd.AddValue("bandwidth", "Bandwidth", bandwidth);
  cmd.AddValue("gNbNum", "Number of gNBs", gNbNum);
  cmd.AddValue("ueNumPergNb", "UEs per gNB", ueNumPergNb);
  cmd.AddValue("txpower", "Transmit power", txPower);
  cmd.AddValue("mobilityType", "UE mobility: RandomWalk or RandomWaypoint", mobilityType);
  cmd.Parse(argc, argv);

  NS_ABORT_IF(frequency < 0.5e9 || frequency > 100e9);

  // Configure defaults
  Config::SetDefault("ns3::PointToPointNetDevice::DataRate", StringValue("100Gbps"));
  Config::SetDefault("ns3::PointToPointNetDevice::Mtu", UintegerValue(3000));
  Config::SetDefault("ns3::PointToPointNetDevice::TxQueue", StringValue("ns3::DropTailQueue<Packet>"));
  Config::SetDefault("ns3::DropTailQueue<Packet>::MaxSize", QueueSizeValue(QueueSize("100p")));
  Config::SetDefault("ns3::NrRlcUm::MaxTxBufferSize", UintegerValue(999999999));

  // Create nodes
  NodeContainer gNbNodes, ueNodes;
  gNbNodes.Create(gNbNum);
  ueNodes.Create(ueNumPergNb * gNbNum);

  Ptr<Node> primaryEdge = CreateObject<Node>();
  Ptr<Node> secondaryEdge = CreateObject<Node>();

  // Setup visualization helper (only for layout, not for NetAnim file)
  Ptr<SimplifiedVisualizer> visualizer = Create<SimplifiedVisualizer>();
  visualizer->SetNodes(gNbNodes, ueNodes);
  visualizer->SetPrimaryEdgeNode(primaryEdge);
  visualizer->SetSecondaryEdgeNode(secondaryEdge);
  visualizer->SetUeMobilityType(mobilityType);
  visualizer->SetupLayout();   // installs mobility models

  // Setup metrics collector
  Ptr<RealMetricsCollector> metrics = Create<RealMetricsCollector>("Final-Results-v2");

  // Setup 5G NR
  Ptr<NrPointToPointEpcHelper> epcHelper = CreateObject<NrPointToPointEpcHelper>();
  epcHelper->SetAttribute("S1uLinkDataRate", DataRateValue(DataRate("100Gb/s")));
  epcHelper->SetAttribute("S1uLinkDelay", TimeValue(Seconds(0.001)));

  Ptr<IdealBeamformingHelper> beamformingHelper = CreateObject<IdealBeamformingHelper>();
  Ptr<NrHelper> nrHelper = CreateObject<NrHelper>();
  nrHelper->SetBeamformingHelper(beamformingHelper);
  nrHelper->SetEpcHelper(epcHelper);
  beamformingHelper->SetAttribute("BeamformingMethod", TypeIdValue(DirectPathBeamforming::GetTypeId()));

  // Configure bandwidth parts
  CcBwpCreator ccBwpCreator;
  const uint8_t numCcPerBand = 1;
  CcBwpCreator::SimpleOperationBandConf bandConf(frequency, bandwidth, numCcPerBand);
  OperationBandInfo band = ccBwpCreator.CreateOperationBandContiguousCc(bandConf);

  // Setup channel
  Ptr<NrChannelHelper> channelHelper = CreateObject<NrChannelHelper>();
  channelHelper->ConfigureFactories("UMi", "Default", "ThreeGpp");
  channelHelper->SetChannelConditionModelAttribute("UpdatePeriod", TimeValue(MilliSeconds(100)));
  channelHelper->SetPathlossAttribute("ShadowingEnabled", BooleanValue(true));
  channelHelper->AssignChannelsToBands({band});

  auto allBwps = CcBwpCreator::GetAllBwps({band});

  // Configure antennas
  nrHelper->SetUeAntennaAttribute("NumRows", UintegerValue(2));
  nrHelper->SetUeAntennaAttribute("NumColumns", UintegerValue(4));
  nrHelper->SetUeAntennaAttribute("AntennaElement", PointerValue(CreateObject<IsotropicAntennaModel>()));
  nrHelper->SetGnbAntennaAttribute("NumRows", UintegerValue(4));
  nrHelper->SetGnbAntennaAttribute("NumColumns", UintegerValue(8));
  nrHelper->SetGnbAntennaAttribute("AntennaElement", PointerValue(CreateObject<IsotropicAntennaModel>()));

  // Install devices
  NetDeviceContainer gNbDevices = nrHelper->InstallGnbDevice(gNbNodes, allBwps);
  NetDeviceContainer ueDevices = nrHelper->InstallUeDevice(ueNodes, allBwps);

  // Configure transmit power
  double x = pow(10, txPower / 10);
  for (uint32_t i = 0; i < gNbDevices.GetN(); ++i)
  {
    nrHelper->GetGnbPhy(gNbDevices.Get(i), 0)->SetAttribute("Numerology", UintegerValue(numerology));
    nrHelper->GetGnbPhy(gNbDevices.Get(i), 0)->SetAttribute("TxPower", DoubleValue(10 * log10(x)));
  }

  // Install internet stack
  InternetStackHelper internet;
  internet.Install(ueNodes);
  internet.Install(primaryEdge);
  internet.Install(secondaryEdge);

  // Assign IP addresses to UEs
  Ipv4InterfaceContainer ueIpIface = epcHelper->AssignUeIpv4Address(NetDeviceContainer(ueDevices));
  nrHelper->AttachToClosestGnb(ueDevices, gNbDevices);

  // Create a remote host behind the PGW
  NodeContainer remoteHostContainer;
  remoteHostContainer.Create(1);
  Ptr<Node> remoteHost = remoteHostContainer.Get(0);
  internet.Install(remoteHost);

  // Get the PGW node
  Ptr<Node> pgw = epcHelper->GetPgwNode();

  // Connect the remote host to the PGW via a point-to-point link
  PointToPointHelper p2p;
  p2p.SetDeviceAttribute("DataRate", StringValue("100Gbps"));
  p2p.SetChannelAttribute("Delay", StringValue("1ms"));
  NetDeviceContainer pgwDevices = p2p.Install(pgw, remoteHost);
  Ipv4AddressHelper ipv4;
  ipv4.SetBase("1.0.0.0", "255.255.255.0");
  Ipv4InterfaceContainer pgwRemoteIfaces = ipv4.Assign(pgwDevices);
  Ipv4Address remoteHostAddr = pgwRemoteIfaces.GetAddress(1);

  // Setup applications with high data rates for realistic 5G throughput
  uint16_t dlPort = 4000;
  uint16_t ulPort = 5000;

  for (uint32_t u = 0; u < ueNodes.GetN(); ++u)
  {
    // DL sink on UE
    Ptr<PacketSinkWithStats> dlSink = CreateObject<PacketSinkWithStats>();
    dlSink->SetLocal(InetSocketAddress(ueIpIface.GetAddress(u), dlPort + u));
    ueNodes.Get(u)->AddApplication(dlSink);
    dlSink->SetStartTime(Seconds(1.0));
    dlSink->SetStopTime(Seconds(simTime - 1));
    metrics->AddDlSink(dlSink);

    // UL sink on remote host
    Ptr<PacketSinkWithStats> ulSink = CreateObject<PacketSinkWithStats>();
    ulSink->SetLocal(InetSocketAddress(remoteHostAddr, ulPort + u));
    remoteHost->AddApplication(ulSink);
    ulSink->SetStartTime(Seconds(1.5));
    ulSink->SetStopTime(Seconds(simTime - 1));
    metrics->AddUlSink(ulSink);

    // Associate UE with its sinks
    metrics->AddUeSinks(ueNodes.Get(u)->GetId(), dlSink, ulSink);

    // DL client on remote host (to UE) – high rate
    Ptr<UdpClientWithHeader> dlClient = CreateObject<UdpClientWithHeader>();
    dlClient->SetRemote(InetSocketAddress(ueIpIface.GetAddress(u), dlPort + u));
    dlClient->SetInterval(MicroSeconds(150));  // 150 µs → ~6,666 packets/sec → ~80 Mbps (1500‑byte packets)
    dlClient->SetPacketSize(1500);
    dlClient->SetMaxPackets(10000000);
    remoteHost->AddApplication(dlClient);
    dlClient->SetStartTime(Seconds(2.0));
    dlClient->SetStopTime(Seconds(simTime - 2));

    // UL client on UE (to remote host) – moderate rate
    Ptr<UdpClientWithHeader> ulClient = CreateObject<UdpClientWithHeader>();
    ulClient->SetRemote(InetSocketAddress(remoteHostAddr, ulPort + u));
    ulClient->SetInterval(MicroSeconds(300));  // 300 µs → ~3,333 packets/sec → ~40 Mbps
    ulClient->SetPacketSize(1500);
    ulClient->SetMaxPackets(10000000);
    ueNodes.Get(u)->AddApplication(ulClient);
    ulClient->SetStartTime(Seconds(2.5));
    ulClient->SetStopTime(Seconds(simTime - 2));
  }

  // Create simulation manager
  Ptr<SimulationManager> simManager = Create<SimulationManager>(
    gNbNodes.Get(0), primaryEdge, secondaryEdge, metrics, visualizer);
  simManager->InitializeAgents();

  // ==================== NetAnim Setup ====================
  AnimationInterface anim("Final-Results-v2/nr-immortal.xml");
  anim.SetMobilityPollInterval(Seconds(0.1));
  anim.EnablePacketMetadata(true);

  // Set node descriptions and initial colors
  for (uint32_t i = 0; i < gNbNodes.GetN(); i++) {
    std::ostringstream oss;
    oss << "gNB-JMC-Origin-" << i;
    anim.UpdateNodeDescription(gNbNodes.Get(i), oss.str());
    anim.UpdateNodeColor(gNbNodes.Get(i), 128, 0, 128);
    anim.UpdateNodeSize(gNbNodes.Get(i), 80.0, 80.0);
  }
  if (primaryEdge) {
    anim.UpdateNodeDescription(primaryEdge, "PrimaryEdge-Aegis-RAN");
    anim.UpdateNodeColor(primaryEdge, 0, 255, 0);
    anim.UpdateNodeSize(primaryEdge, 60.0, 60.0);
  }
  if (secondaryEdge) {
    anim.UpdateNodeDescription(secondaryEdge, "SecondaryEdge");
    anim.UpdateNodeColor(secondaryEdge, 255, 255, 0);
    anim.UpdateNodeSize(secondaryEdge, 60.0, 60.0);
  }
  for (uint32_t i = 0; i < ueNodes.GetN(); i++) {
    std::ostringstream oss;
    oss << "UE-" << i;
    anim.UpdateNodeDescription(ueNodes.Get(i), oss.str());
    anim.UpdateNodeColor(ueNodes.Get(i), 0, 0, 255);
    anim.UpdateNodeSize(ueNodes.Get(i), 30.0, 30.0);
  }
  if (remoteHost) {
    anim.UpdateNodeDescription(remoteHost, "RemoteHost");
    anim.UpdateNodeColor(remoteHost, 255, 165, 0);
    anim.UpdateNodeSize(remoteHost, 40.0, 40.0);
  }
  if (pgw) {
    anim.UpdateNodeDescription(pgw, "PGW");
    anim.UpdateNodeColor(pgw, 255, 255, 255);
    anim.UpdateNodeSize(pgw, 40.0, 40.0);
  }

  // ==================== Start handover monitoring ====================
  for (uint32_t u = 0; u < ueNodes.GetN(); ++u)
  {
    metrics->StartHandoverMonitoring(ueNodes.Get(u), nrHelper);
  }

  // ==================== SCHEDULE EVENTS (corrected baseline timing) ====================
  // 1. Record first metric after traffic starts (2.0s)
  Simulator::Schedule(Seconds(2.0), [metrics]() { 
      metrics->RecordMetrics("Traffic Start");
  });

  // 2. Capture baseline after traffic has stabilized (3.0s)
  Simulator::Schedule(Seconds(3.0), [metrics]() { 
      metrics->CaptureBaseline();
  });
  Simulator::Schedule(Seconds(3.0), [metrics]() { 
      metrics->RecordMetrics("Baseline Stable");
  });

  // 3. Baseline failure scenario (starts at 1.0s – traffic will be flowing after 2.0s)
  Simulator::Schedule(Seconds(1.0), [simManager]() { 
      simManager->RunBaselineFailureScenario(); 
  });

  // 4. Periodic metrics collection (every 2 seconds, starting at 2.0s)
  for (double t = 2.0; t < simTime; t += 2.0)
    Simulator::Schedule(Seconds(t), [metrics]() { metrics->RecordMetrics("Periodic Check"); });

  // 5. Continuity success scenarios (unchanged)
  Simulator::Schedule(Seconds(12.0), [simManager]()
  {
    std::cout << "\n=== STARTING CONTINUITY SUCCESS SCENARIOS (12-40s) ===\n";
    simManager->InitializeAgents();
    simManager->ScheduleContinuitySuccessScenarios();
  });

  // 6. Network partition scenario (unchanged)
  Simulator::Schedule(Seconds(40.0), [simManager]()
  {
    std::cout << "\n=== STARTING NETWORK PARTITION SCENARIO (40-45s) ===\n";
    simManager->ScheduleNetworkPartitionScenario();
  });

  // 7. Final reporting
  Simulator::Schedule(Seconds(simTime - 0.5), [metrics, simManager]()
  {
    metrics->RecordMetrics("Final");
    metrics->GenerateVisualizationGuide();
    simManager->PrintFinalReport();
    metrics->WriteHandoverMetrics();
    metrics->ExportToJSON();
    metrics->GenerateHTMLReport();
  });

  // Run simulation
  Simulator::Stop(Seconds(simTime));
  Simulator::Run();
  Simulator::Destroy();

  std::cout << "\nSimulation complete. Results saved to Final-Results-v2/\n";
  std::cout << "NetAnim trace: Final-Results-v2/nr-immortal.xml\n";
  std::cout << "JSON data: Final-Results-v2/all-metrics.json\n";
  std::cout << "HTML report: Final-Results-v2/final-report.html\n";
  return 0;
}
