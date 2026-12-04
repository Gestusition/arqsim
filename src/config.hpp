#pragma once
// ============================================================================
//  ARQSIM DEFAULT CONFIGURATION (Code-Level Settings)
// ----------------------------------------------------------------------------
//  Packet loss rate and two-server comparison parameters can be changed:
//    1) Directly here in code (edit kPacketLoss and rebuild), OR
//    2) From the terminal via `--loss 0.05` (or `--loss 5%`) / `.\run.ps1 -Loss 0.05`.
// ============================================================================
#include <cstddef>
#include <cstdint>

namespace arq::defaults {

// Default packet loss probability in [0.0, 1.0). Example: 0.05 = 5% packet loss.
inline constexpr double kPacketLoss = 0.05;

// Default round-trip propagation delay (ms) and link rate (Mbit/s).
inline constexpr double kRttMs = 50.0;
inline constexpr double kRateMbps = 2.0;

// Default protocol pair for two-server visual comparison (no 400-run sweep).
inline constexpr const char* kProto1 = "sw";    // Protocol 1: Stop-and-Wait
inline constexpr const char* kProto2 = "gbn";   // Protocol 2: Go-Back-N
inline constexpr int kWindow = 8;               // Window size N for GBN / SR
inline constexpr std::size_t kPayloadBytes = 1000;

// Default real image sent between Server 1 (Sender) and Server 2 (Receiver).
inline constexpr const char* kImagePath = "assets/NationalGeographic_2572187_16x9.avif";

// Two-server UDP endpoints:
//   Server 1 (Sender Server)   : 127.0.0.1:50000
//   Server 2 (Receiver Server) : 127.0.0.1:50020
inline constexpr const char* kServer1Host = "127.0.0.1";
inline constexpr std::uint16_t kServer1Port = 50000;
inline constexpr const char* kServer2Host = "127.0.0.1";
inline constexpr std::uint16_t kServer2Port = 50020;

}  // namespace arq::defaults
