#pragma once

#include <string>

// Finds new versions on our GitHub page and installs them.
namespace launcher::updater {
// Deletes what the last update left behind.
void clean_up();

// These return at once; state() tells how it is going.
void check();
void install();
void cancel();

// What the page needs to know, as JSON.
std::string state();

// Call once the new version is in place and the window is closed.
bool start_new_version();
} // namespace launcher::updater
