// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

// Reads this PC's network state for the "Can't see my TV?" check. Read-only:
// it sends one discovery query and runs read-only status commands; it
// changes no setting. Blocking (a few seconds, at most about 25), so call it
// off the UI thread.
#pragma once

#include "airplay/network_check.hpp"

#include <string>

// `ip` is the TV's address if the user typed one (empty otherwise).
// `displays_found` is how many displays the dock already lists.
airplay::NetworkFacts probe_network(const std::string &ip, int displays_found);
