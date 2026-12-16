/*
 * DMM1 TCP server: up to 4 clients; each "R\n" gets one line. The request
 * parsing and the line come from dmm_core (host-tested); this file is only
 * the lwIP socket loop.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdint.h>

void tcp_server_start(uint16_t port);
