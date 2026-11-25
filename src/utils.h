// Copyright 2026 TermeHansen
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#pragma once

#include <string>

/// @brief Generate a unique client ID based on hardware information
/// @param friendly_name Friendly name to use as base (if available)
/// @return Unique client ID string
std::string generate_client_id(const std::string& friendly_name = "");

/// @brief Get hardware MAC address as a string
/// @return MAC address string or empty string if not available
std::string get_mac_address();

/// @brief Get system serial number (if available)
/// @return Serial number string or empty string if not available
std::string get_system_serial();

/// @brief Longest friendly name client/hello may carry: the dev spec's 64-byte UTF-8 cap, which
/// sendspin-cpp applies to SendspinClientConfig::name
inline constexpr size_t MAX_FRIENDLY_NAME_BYTES = 64;

/// @brief Cut a UTF-8 string to at most max_bytes without splitting a character
/// @param text The string to cut
/// @param max_bytes Byte budget
/// @return text, or its longest prefix of at most max_bytes bytes that ends on a character
///         boundary
std::string utf8_truncate(const std::string& text, size_t max_bytes);