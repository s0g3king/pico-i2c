/* cmd.h command parsing and dispatch for the host protocol (docs/PROTOCOL.md) */
/* author: s0g3king */

#pragma once

#define LINE_SIZE 128

// Handle one complete command line (no line ending). Prints the reply,
// ending with exactly one OK or ERR line. Modifies line in place.
void cmd_handle(char *line);
