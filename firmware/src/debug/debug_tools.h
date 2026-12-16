#pragma once
// USB serial debug commands (lines starting with '#'), only in the cyd_debug
// build: #page <id>, #snap <name>, #demo [0|1|2], #timer <i> <secs>, #alert, #mem.
// In other builds debug_command() ignores the line.
void debug_command(const char* line);
